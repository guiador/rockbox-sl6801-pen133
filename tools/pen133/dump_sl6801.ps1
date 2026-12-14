# Read-only Smartlink SL6801 2 MiB SPI NOR flash dumper & verifier
$ErrorActionPreference = 'Stop'

$outDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$binPath = Join-Path $outDir 'pen133_2.0.65_backup_2MB.bin'
$infoPath = Join-Path $outDir 'backup_info.txt'

# 1. Verify VID_301A&PID_2800 is present
$dev = Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_301A&PID_2800' }
if (-not $dev) {
    throw "Device USB\VID_301A&PID_2800 is NOT present. Please reconnect in bootloader mode."
}

$code = @'
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

public class SlDumper {
    const uint GENERIC_READ = 0x80000000;
    const uint GENERIC_WRITE = 0x40000000;
    const uint FILE_SHARE_READ = 1;
    const uint FILE_SHARE_WRITE = 2;
    const uint OPEN_EXISTING = 3;
    const uint IOCTL_SCSI_PASS_THROUGH_DIRECT = 0x0004D014;

    [StructLayout(LayoutKind.Sequential)]
    struct SCSI_PASS_THROUGH_DIRECT {
        public ushort Length;
        public byte ScsiStatus;
        public byte PathId;
        public byte TargetId;
        public byte Lun;
        public byte CdbLength;
        public byte SenseInfoLength;
        public byte DataIn;
        public uint DataTransferLength;
        public uint TimeOutValue;
        public IntPtr DataBuffer;
        public uint SenseInfoOffset;
        [MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
        public byte[] Cdb;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct SPTD_WITH_SENSE {
        public SCSI_PASS_THROUGH_DIRECT sptd;
        public uint Filler;
        [MarshalAs(UnmanagedType.ByValArray, SizeConst = 32)]
        public byte[] SenseBuf;
    }

    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern IntPtr CreateFile(string lpFileName, uint dwDesiredAccess, uint dwShareMode, IntPtr lpSecurityAttributes, uint dwCreationDisposition, uint dwFlagsAndAttributes, IntPtr hTemplateFile);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool DeviceIoControl(IntPtr hDevice, uint dwIoControlCode, ref SPTD_WITH_SENSE lpInBuffer, int nInBufferSize, ref SPTD_WITH_SENSE lpOutBuffer, int nOutBufferSize, out int lpBytesReturned, IntPtr lpOverlapped);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool CloseHandle(IntPtr hObject);

    static void SendScsi(IntPtr h, byte[] cdb, byte cdbLen, byte dataIn, byte[] dataBuf) {
        SPTD_WITH_SENSE s = new SPTD_WITH_SENSE();
        s.sptd.Length = (ushort)Marshal.SizeOf(typeof(SCSI_PASS_THROUGH_DIRECT));
        s.sptd.CdbLength = cdbLen;
        s.sptd.SenseInfoLength = 32;
        s.sptd.DataIn = dataIn;
        s.sptd.DataTransferLength = dataBuf != null ? (uint)dataBuf.Length : 0;
        s.sptd.TimeOutValue = 5;
        s.sptd.SenseInfoOffset = (uint)Marshal.OffsetOf(typeof(SPTD_WITH_SENSE), "SenseBuf");
        s.sptd.Cdb = new byte[16];
        Array.Copy(cdb, s.sptd.Cdb, Math.Min(cdb.Length, 16));
        s.SenseBuf = new byte[32];

        GCHandle pin = default(GCHandle);
        if (dataBuf != null && dataBuf.Length > 0) {
            pin = GCHandle.Alloc(dataBuf, GCHandleType.Pinned);
            s.sptd.DataBuffer = pin.AddrOfPinnedObject();
        }
        try {
            int ret;
            int sz = Marshal.SizeOf(typeof(SPTD_WITH_SENSE));
            bool ok = DeviceIoControl(h, IOCTL_SCSI_PASS_THROUGH_DIRECT, ref s, sz, ref s, sz, out ret, IntPtr.Zero);
            if (!ok) {
                throw new Exception("DeviceIoControl failed, Win32 err=" + Marshal.GetLastWin32Error());
            }
            if (s.sptd.ScsiStatus != 0) {
                throw new Exception("SCSI error status=" + s.sptd.ScsiStatus);
            }
        } finally {
            if (pin.IsAllocated) pin.Free();
        }
    }

    static byte[] ReadFlashRange(IntPtr h, uint addr, int length) {
        byte[] dst = new byte[length];
        byte[] chunk = new byte[4096];
        for (int off = 0; off < length; off += 4096) {
            int n = Math.Min(4096, length - off);
            byte[] buf = (n == 4096) ? chunk : new byte[n];
            byte[] cdb = new byte[16];
            cdb[0] = 0xC0;
            cdb[1] = 0x07; // CMD_SL_READ (read-only)
            BitConverter.GetBytes((uint)n).CopyTo(cdb, 2);
            BitConverter.GetBytes((uint)(addr + off)).CopyTo(cdb, 6);
            SendScsi(h, cdb, 16, 1, buf);
            Array.Copy(buf, 0, dst, off, n);
        }
        return dst;
    }

    static string Sha256Hex(byte[] data) {
        using (SHA256 sha = SHA256.Create()) {
            byte[] hash = sha.ComputeHash(data);
            return BitConverter.ToString(hash).Replace("-", "").ToLowerInvariant();
        }
    }

    public static void DumpAndVerify(string devicePath, string binPath, string infoPath) {
        IntPtr h = CreateFile(devicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, IntPtr.Zero, OPEN_EXISTING, 0, IntPtr.Zero);
        if (h == new IntPtr(-1)) {
            throw new Exception("CreateFile(" + devicePath + ") failed, Win32 err=" + Marshal.GetLastWin32Error());
        }
        try {
            // 1. INQUIRY (0x12)
            byte[] inq = new byte[0x24];
            SendScsi(h, new byte[] { 0x12, 0, 0, 0, 0x24, 0 }, 6, 1, inq);
            string inqAscii = Encoding.ASCII.GetString(inq, 8, 28).TrimEnd();
            if (!inqAscii.StartsWith("SMTLINK DEVICE")) {
                throw new Exception("Unexpected INQUIRY string: " + inqAscii);
            }

            // 2. CMD_SL_INIT (0xC0 0x81, len=2)
            byte[] cdbInit = new byte[16];
            cdbInit[0] = 0xC0; cdbInit[1] = 0x81; cdbInit[2] = 0x02;
            SendScsi(h, cdbInit, 16, 2, null);

            // 3. CMD_SL_READID (0xC0 0x00, len=4)
            byte[] fid = new byte[4];
            byte[] cdbId = new byte[16];
            cdbId[0] = 0xC0; cdbId[1] = 0x00; cdbId[2] = 0x04;
            SendScsi(h, cdbId, 16, 1, fid);
            uint flashId = BitConverter.ToUInt32(fid, 0);

            // 4. Verify 0x200000 wraparound == HLKJ
            byte[] wrap = ReadFlashRange(h, 0x200000, 16);
            string wrapMagic = Encoding.ASCII.GetString(wrap, 0, 4);
            if (wrapMagic != "HLKJ") {
                throw new Exception("Expected HLKJ wraparound at 0x200000, got: " + BitConverter.ToString(wrap, 0, 4));
            }

            // 5. Read full 2 MiB twice
            const int flashSize = 2 * 1024 * 1024;
            byte[] pass1 = ReadFlashRange(h, 0, flashSize);
            string sha1 = Sha256Hex(pass1);

            byte[] pass2 = ReadFlashRange(h, 0, flashSize);
            string sha2 = Sha256Hex(pass2);

            if (sha1 != sha2) {
                throw new Exception("SHA-256 mismatch between Pass 1 (" + sha1 + ") and Pass 2 (" + sha2 + ")");
            }

            // 6. Verify magic headers
            string magic0 = Encoding.ASCII.GetString(pass1, 0x000000, 4);
            string magicFirm = Encoding.ASCII.GetString(pass1, 0x00D010, 4);
            string magicPsmp = Encoding.ASCII.GetString(pass1, 0x00D020, 4);
            if (magic0 != "HLKJ") throw new Exception("Invalid magic at 0x000000: " + magic0);
            if (magicFirm != "FIRM") throw new Exception("Invalid magic at 0x00D010: " + magicFirm);

            // 7. Write binary and metadata
            File.WriteAllBytes(binPath, pass1);

            StringBuilder sb = new StringBuilder();
            sb.AppendLine("Timestamp: " + DateTimeOffset.Now.ToString("o"));
            sb.AppendLine("Device: " + devicePath);
            sb.AppendLine("INQUIRY: " + inqAscii);
            sb.AppendLine(string.Format("FLASH_ID: 0x{0:X8} (raw: {1:X2} {2:X2} {3:X2} {4:X2})", flashId, fid[0], fid[1], fid[2], fid[3]));
            sb.AppendLine("FlashSizeBytes: " + flashSize);
            sb.AppendLine("Wraparound0x200000: " + wrapMagic);
            sb.AppendLine("Pass1_SHA256: " + sha1);
            sb.AppendLine("Pass2_SHA256: " + sha2);
            sb.AppendLine("Header_0x000000: " + magic0);
            sb.AppendLine(string.Format("Bootloader_LoadAddr=0x{0:X8}, Entry=0x{1:X8}, HeaderLen=0x{2:X}, BootLen=0x{3:X}, AppTableOff=0x{4:X}",
                BitConverter.ToUInt32(pass1, 4),
                BitConverter.ToUInt32(pass1, 8),
                BitConverter.ToUInt32(pass1, 12),
                BitConverter.ToUInt32(pass1, 16),
                BitConverter.ToUInt32(pass1, 0x20)));
            sb.AppendLine(string.Format("Part0_FIRM: off=0x{0:X8}, size=0x{1:X8}, crc32_or_val=0x{2:X8}",
                BitConverter.ToUInt32(pass1, 0xD014),
                BitConverter.ToUInt32(pass1, 0xD018),
                BitConverter.ToUInt32(pass1, 0xD01C)));
            sb.AppendLine(string.Format("Part1_{0}: off=0x{1:X8}, size=0x{2:X8}, val=0x{3:X8}",
                magicPsmp,
                BitConverter.ToUInt32(pass1, 0xD024),
                BitConverter.ToUInt32(pass1, 0xD028),
                BitConverter.ToUInt32(pass1, 0xD02C)));

            File.WriteAllText(infoPath, sb.ToString(), Encoding.UTF8);
            Console.WriteLine(sb.ToString());
        } finally {
            CloseHandle(h);
        }
    }
}
'@

Add-Type -TypeDefinition $code -Language CSharp
[SlDumper]::DumpAndVerify('\\.\D:', $binPath, $infoPath)
Get-Item -LiteralPath $binPath | Select-Object FullName, Length, LastWriteTime | Format-List

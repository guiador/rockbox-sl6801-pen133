<#
.SYNOPSIS
Flashes and verifies Smartlink SL6801 (VID_301A&PID_2800) SPI NOR flash using the
official rockslop YP3 SRAM service payload (svc.bin), preserving bootloader
[0x000000..0x00E000) and NVRAM [0x1FC000..0x200000).
#>
param(
    [string]$ImagePath  = "",
    [string]$BackupPath = "",
    [string]$SvcPath    = "",
    [string]$DevicePath = "",
    [uint32]$StartOffset = 0x00E000,
    [uint32]$EndOffset   = 0x150000,
    [switch]$DryRun,
    [switch]$NoBoot
)

$ErrorActionPreference = 'Stop'

$outDir = $PSScriptRoot
$rootDir = Split-Path -Parent $outDir
if ([string]::IsNullOrWhiteSpace($ImagePath))  { $ImagePath  = Join-Path $outDir  'pen133_rockbox_voice_2MB.bin' }
if ([string]::IsNullOrWhiteSpace($BackupPath)) { $BackupPath = Join-Path $rootDir 'pen133_2.0.65_backup_2MB.bin' }
if ([string]::IsNullOrWhiteSpace($SvcPath))    { $SvcPath    = Join-Path $outDir  'tools\yp3_svc.bin' }

if (!(Test-Path $ImagePath))  { throw "No existe ImagePath: $ImagePath" }
if (!(Test-Path $BackupPath)) { throw "No existe BackupPath: $BackupPath" }
if (!(Test-Path $SvcPath))    { throw "No existe SvcPath: $SvcPath" }

$dev = Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_301A&PID_2800' }
if (-not $dev) {
    throw "No se detecta USB\VID_301A&PID_2800. Conecta la grabadora en modo bootloader."
}

if ([string]::IsNullOrWhiteSpace($DevicePath)) {
    $candidates = Get-Volume | Where-Object { $_.DriveType -eq 'Removable' -and $_.DriveLetter } | Sort-Object DriveLetter
    foreach ($c in $candidates) {
        if ($c.Size -eq 0) {
            $DevicePath = "\\.\$($c.DriveLetter):"
            break
        }
    }
    if ([string]::IsNullOrWhiteSpace($DevicePath)) {
        $DevicePath = '\\.\D:'
    }
}

$code = @'
using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public class SlFlasher {
    const uint GENERIC_READ  = 0x80000000;
    const uint GENERIC_WRITE = 0x40000000;
    const uint FILE_SHARE_READ  = 1;
    const uint FILE_SHARE_WRITE = 2;
    const uint OPEN_EXISTING = 3;
    const uint IOCTL_SCSI_PASS_THROUGH_DIRECT = 0x0004D014;
    const uint FSCTL_LOCK_VOLUME     = 0x00090018;
    const uint FSCTL_DISMOUNT_VOLUME = 0x00090020;

    const uint LOAD        = 0x806000u;
    const uint ENTRY       = 0x806001u;
    const uint ARGS        = 0x806C00u;
    const uint RESULT      = 0x806C40u;
    const uint STAGE       = 0x807000u;
    const uint SVC_MAGIC   = 0x56533359u;
    const uint REPLY_MAGIC = 0x50523359u;
    const uint TINY_AT     = 0x800DE8u + 8u + 64u; // 0x800E30

    const uint SECTOR      = 4096u;
    const uint FLASH_SIZE  = 2u * 1024u * 1024u;
    const uint WRITABLE_LO = 0x00E000u;
    const uint WRITABLE_HI = 0x1FC000u;

    static readonly ushort[] TINY = new ushort[] {
        0xf8d4, 0x2210, 0xf8d4, 0x1219, 0x80e2,
        0xf640, 0x332b, 0xf104, 0x0008, 0x4718
    };

    static readonly string[] STATUS = new string[] {
        "ok", "bad_args", "spi_busy", "spi_timeout", "flash_state",
        "wel", "wip_timeout", "verify", "stage_crc", "pmu",
        "pmu_flags", "unchanged"
    };

    enum Op : uint {
        Info = 0, Read32 = 1, Write32 = 2, PmuRead = 3, PmuWrite = 4,
        Boot = 5, ResetToRom = 6, FlashCrc = 7, FlashSector = 8,
        FlashRead = 9, Jedec = 10
    }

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
    static extern IntPtr CreateFile(string lpFileName, uint dwDesiredAccess, uint dwShareMode,
        IntPtr lpSecurityAttributes, uint dwCreationDisposition, uint dwFlagsAndAttributes, IntPtr hTemplateFile);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool DeviceIoControl(IntPtr hDevice, uint dwIoControlCode,
        ref SPTD_WITH_SENSE lpInBuffer, int nInBufferSize,
        ref SPTD_WITH_SENSE lpOutBuffer, int nOutBufferSize,
        out int lpBytesReturned, IntPtr lpOverlapped);

    [DllImport("kernel32.dll", SetLastError = true, EntryPoint = "DeviceIoControl")]
    static extern bool DeviceIoControlRaw(IntPtr hDevice, uint dwIoControlCode,
        IntPtr lpInBuffer, int nInBufferSize,
        IntPtr lpOutBuffer, int nOutBufferSize,
        out int lpBytesReturned, IntPtr lpOverlapped);

    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool CloseHandle(IntPtr hObject);

    static bool TryFsctl(IntPtr h, uint code) {
        int got;
        return DeviceIoControlRaw(h, code, IntPtr.Zero, 0, IntPtr.Zero, 0, out got, IntPtr.Zero);
    }

    static bool LockAndDismount(IntPtr h) {
        Stopwatch sw = Stopwatch.StartNew();
        while (sw.ElapsedMilliseconds < 3000) {
            if (TryFsctl(h, FSCTL_LOCK_VOLUME)) {
                TryFsctl(h, FSCTL_DISMOUNT_VOLUME);
                return true;
            }
            Thread.Sleep(200);
        }
        return false;
    }

    static byte[] MakeCdb(byte cmd, uint len, uint addr) {
        byte[] c = new byte[16];
        c[0] = 0xC0;
        c[1] = cmd;
        BitConverter.GetBytes(len).CopyTo(c, 2);
        BitConverter.GetBytes(addr).CopyTo(c, 6);
        return c;
    }

    static void SendScsi(IntPtr h, byte[] cdb, byte cdbLen, byte dataIn, byte[] dataBuf, uint timeoutSec) {
        SPTD_WITH_SENSE s = new SPTD_WITH_SENSE();
        s.sptd.Length = (ushort)Marshal.SizeOf(typeof(SCSI_PASS_THROUGH_DIRECT));
        s.sptd.CdbLength = cdbLen;
        s.sptd.SenseInfoLength = 32;
        s.sptd.DataIn = dataIn;
        s.sptd.DataTransferLength = dataBuf != null ? (uint)dataBuf.Length : 0u;
        s.sptd.TimeOutValue = timeoutSec;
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
                throw new IOException("DeviceIoControl failed, Win32 err=" + Marshal.GetLastWin32Error());
            }
            if (s.sptd.ScsiStatus != 0) {
                throw new InvalidOperationException("SCSI error status=" + s.sptd.ScsiStatus);
            }
        } finally {
            if (pin.IsAllocated) pin.Free();
        }
    }

    static void WriteMem(IntPtr h, uint addr, byte[] data) {
        for (int off = 0; off < data.Length; off += 1024) {
            int n = Math.Min(1024, data.Length - off);
            byte[] chunk = new byte[n];
            Array.Copy(data, off, chunk, 0, n);
            SendScsi(h, MakeCdb(9, (uint)n, addr + (uint)off), 16, 0, chunk, 5);
        }
    }

    static bool tinyLoaded = false;

    static byte[] ReadMem(IntPtr h, uint addr, int len) {
        if (!tinyLoaded) {
            byte[] code = new byte[TINY.Length * 2];
            for (int i = 0; i < TINY.Length; i++) {
                BitConverter.GetBytes(TINY[i]).CopyTo(code, i * 2);
            }
            WriteMem(h, TINY_AT, code);
            tinyLoaded = true;
        }
        byte[] dst = new byte[len];
        int off = 0;
        while (off < len) {
            int k = Math.Min(64, len - off);
            byte[] buf = new byte[k];
            SendScsi(h, MakeCdb(10, addr + (uint)off, TINY_AT | 1u), 16, 1, buf, 5);
            Array.Copy(buf, 0, dst, off, k);
            off += k;
        }
        return dst;
    }

    static uint[] ParseWords16(byte[] raw) {
        uint[] w = new uint[16];
        for (int i = 0; i < 16; i++) {
            w[i] = BitConverter.ToUInt32(raw, i * 4);
        }
        return w;
    }

    static uint[] CallSvc(IntPtr h, Op op, uint a0, uint a1, uint a2, byte[] stageData, uint timeoutSec, out string st) {
        byte[] args = new byte[128];
        BitConverter.GetBytes(SVC_MAGIC).CopyTo(args, 0);
        BitConverter.GetBytes((uint)op).CopyTo(args, 4);
        BitConverter.GetBytes(a0).CopyTo(args, 8);
        BitConverter.GetBytes(a1).CopyTo(args, 12);
        BitConverter.GetBytes(a2).CopyTo(args, 16);
        WriteMem(h, ARGS, args);
        if (stageData != null) {
            WriteMem(h, STAGE, stageData);
        }
        byte[] raw = new byte[64];
        SendScsi(h, MakeCdb(10, 0, ENTRY), 16, 1, raw, timeoutSec);
        uint[] w = ParseWords16(raw);
        if (w[0] != REPLY_MAGIC || w[1] != (uint)op) {
            raw = ReadMem(h, RESULT, 64);
            w = ParseWords16(raw);
            if (w[0] != REPLY_MAGIC || w[1] != (uint)op) {
                throw new InvalidOperationException(string.Format("{0}: bad payload reply magic=0x{1:X8} op={2}", op, w[0], w[1]));
            }
        }
        uint stIdx = w[2];
        st = (stIdx < STATUS.Length) ? STATUS[stIdx] : ("unknown_" + stIdx);
        return w;
    }

    static uint[] CallOk(IntPtr h, Op op, uint a0, uint a1, uint a2) {
        string st;
        uint[] w = CallSvc(h, op, a0, a1, a2, null, 8, out st);
        if (st != "ok") {
            throw new InvalidOperationException(string.Format("{0} failed with status={1}", op, st));
        }
        return w;
    }

    static uint Crc32(byte[] data, int offset, int len) {
        uint crc = 0xFFFFFFFFu;
        for (int i = 0; i < len; i++) {
            crc ^= data[offset + i];
            for (int b = 0; b < 8; b++) {
                crc = ((crc & 1u) != 0) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
            }
        }
        return crc ^ 0xFFFFFFFFu;
    }

    static uint[] ReadAllFlashCrcs(IntPtr h) {
        uint[] crcs = new uint[512];
        for (uint batch = 0; batch < 2; batch++) {
            uint startSec = batch * 256u;
            string st;
            CallSvc(h, Op.FlashCrc, startSec * SECTOR, 256u, 0, null, 10, out st);
            if (st != "ok") {
                throw new InvalidOperationException("Op.FlashCrc failed: " + st);
            }
            byte[] raw = ReadMem(h, STAGE, 256 * 4);
            for (int i = 0; i < 256; i++) {
                crcs[startSec + (uint)i] = BitConverter.ToUInt32(raw, i * 4);
            }
        }
        return crcs;
    }

    static uint[] ReadAllFlashCrcsWithRetry(ref IntPtr h, string devicePath, byte[] svc) {
        Exception lastEx = null;
        for (int attempt = 1; attempt <= 3; attempt++) {
            try {
                return ReadAllFlashCrcs(h);
            } catch (Exception ex) {
                lastEx = ex;
                if (attempt == 3) break;
                Console.WriteLine(string.Format("ReadAllFlashCrcs retry {0}/3 after: {1}", attempt, ex.Message));
                Thread.Sleep(500);
                try { CloseHandle(h); } catch {}
                h = OpenAndLoadSvc(devicePath, svc);
            }
        }
        throw lastEx;
    }

    static IntPtr OpenAndLoadSvc(string devicePath, byte[] svc) {
        IntPtr h = CreateFile(devicePath, GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, IntPtr.Zero, OPEN_EXISTING, 0, IntPtr.Zero);
        if (h == new IntPtr(-1)) {
            throw new Exception("CreateFile(" + devicePath + ") failed, Win32 err=" + Marshal.GetLastWin32Error());
        }
        try {
            if (!LockAndDismount(h)) {
                Console.WriteLine("Warning: FSCTL_LOCK_VOLUME failed after 3s (continuing via SCSI pass-through).");
            }
            byte[] inq = new byte[0x24];
            SendScsi(h, new byte[] { 0x12, 0, 0, 0, 0x24, 0 }, 6, 1, inq, 5);
            string inqAscii = Encoding.ASCII.GetString(inq, 8, 28).TrimEnd('\0', ' ');
            Console.WriteLine("INQUIRY: " + inqAscii);
            if (!inqAscii.StartsWith("SMTLINK DEVICE")) {
                throw new Exception("Dispositivo inesperado (se esperaba SMTLINK DEVICE): " + inqAscii);
            }
            tinyLoaded = false;
            WriteMem(h, LOAD, svc);
            byte[] svcBack = ReadMem(h, LOAD, svc.Length);
            if (svcBack.Length != svc.Length) throw new Exception("svc readback length mismatch");
            for (int i = 0; i < svc.Length; i++) {
                if (svcBack[i] != svc[i]) throw new Exception("svc readback mismatch at byte " + i);
            }
            Console.WriteLine(string.Format("svc.bin loaded and verified in SRAM ({0} bytes @ 0x{1:X6})", svc.Length, LOAD));
            uint[] info = CallOk(h, Op.Info, 0, 0, 0);
            uint cpuid = info[8];
            Console.WriteLine(string.Format("Op.Info: CPUID=0x{0:X8}, VTOR=0x{1:X8}, SPIC_BAUD=0x{2:X8}", cpuid, info[7], info[12]));
            if (cpuid != 0x410FC241u) {
                throw new Exception(string.Format("CPUID inesperado: 0x{0:X8} (esperado 0x410FC241)", cpuid));
            }
            return h;
        } catch {
            try { CloseHandle(h); } catch {}
            throw;
        }
    }

    static string FlashSectorWithRetry(ref IntPtr h, string devicePath, byte[] svc, uint addr, uint secCrc, byte[] secBuf) {
        Exception lastEx = null;
        for (int attempt = 1; attempt <= 4; attempt++) {
            try {
                string st;
                CallSvc(h, Op.FlashSector, addr, secCrc, 0, secBuf, 10, out st);
                return st;
            } catch (Exception ex) {
                if (!(ex is IOException) && !(ex is InvalidOperationException)) throw;
                lastEx = ex;
                if (attempt == 4) break;
                Console.WriteLine(string.Format("FlashSector 0x{0:X6} retry {1}/4 after: {2}", addr, attempt, ex.Message));
                Thread.Sleep(500);
                try { CloseHandle(h); } catch {}
                h = OpenAndLoadSvc(devicePath, svc);
            }
        }
        throw lastEx;
    }

    public static void Run(string devicePath, string imagePath, string backupPath, string svcPath,
                           uint startOffset, uint endOffset, bool dryRun, bool noBoot) {
        tinyLoaded = false;
        byte[] img = File.ReadAllBytes(imagePath);
        byte[] bak = File.ReadAllBytes(backupPath);
        byte[] svc = File.ReadAllBytes(svcPath);

        if (img.Length != FLASH_SIZE) throw new Exception("Image must be 2 MiB exact.");
        if (bak.Length != FLASH_SIZE) throw new Exception("Backup must be 2 MiB exact.");
        if (svc.Length == 0 || svc.Length > 3072) throw new Exception("svc.bin size invalid: " + svc.Length);
        if ((startOffset % SECTOR) != 0 || (endOffset % SECTOR) != 0 ||
            startOffset < WRITABLE_LO || endOffset > WRITABLE_HI || startOffset >= endOffset) {
            throw new Exception(string.Format("Invalid flash range [0x{0:X6}..0x{1:X6})", startOffset, endOffset));
        }

        // Guard untouched regions in image match backup byte-for-byte
        for (int i = 0; i < (int)WRITABLE_LO; i++) {
            if (img[i] != bak[i]) throw new Exception("Image bootloader bytes [0..0xE000) differ from backup!");
        }
        for (int i = (int)WRITABLE_HI; i < (int)FLASH_SIZE; i++) {
            if (img[i] != bak[i]) throw new Exception("Image NVRAM bytes [0x1FC000..0x200000) differ from backup!");
        }

        IntPtr h = OpenAndLoadSvc(devicePath, svc);

        try {

            // Step D: Op::Jedec
            uint[] jedec = CallOk(h, Op.Jedec, 0, 0, 0);
            byte j0 = (byte)(jedec[3] & 0xffu);
            byte j1 = (byte)((jedec[3] >> 8) & 0xffu);
            byte j2 = (byte)((jedec[3] >> 16) & 0xffu);
            Console.WriteLine(string.Format("Op.Jedec: {0:X2} {1:X2} {2:X2}", j0, j1, j2));
            if (j0 != 0x85 || j1 != 0x60 || j2 != 0x15) {
                throw new Exception("Flash JEDEC inesperado (esperado 85 60 15 P25Q16H)");
            }

            // Step E: Battery guard (ensure PMU[0x47] bit 0 is on so ADC reads real voltage after POR)
            try {
                uint r47 = CallOk(h, Op.PmuRead, 0x47, 0, 0)[3];
                CallOk(h, Op.PmuWrite, 0x47, r47 | 0x11u, 0);
                Thread.Sleep(50);
                uint rawBat = CallOk(h, Op.PmuRead, 0x2E, 0, 0)[3];
                CallOk(h, Op.PmuWrite, 0x47, (r47 | 0x01u) & ~0x10u, 0);
                uint mv = (uint)(2800.0 + 14.173 * (rawBat & 127u));
                uint chg = CallOk(h, Op.PmuRead, 0x17, 0, 0)[3];
                bool stopped = false;
                if ((chg & 4u) != 0 && mv >= 4180u) {
                    CallOk(h, Op.PmuWrite, 0x17, chg & ~4u, 0);
                    stopped = true;
                }
                Console.WriteLine(string.Format("Battery: {0} mV (raw=0x{1:X2}, charge_en={2}, stopped={3})",
                    mv, rawBat & 127u, (chg & 4u) != 0, stopped));
            } catch (Exception ex) {
                Console.WriteLine("Battery guard warning (non-fatal): " + ex.Message);
            }

            if (dryRun) {
                uint[] crcs = ReadAllFlashCrcs(h);
                int matched = 0;
                for (int s = 0; s < 512; s++) {
                    uint exp = Crc32(bak, s * (int)SECTOR, (int)SECTOR);
                    if (crcs[s] != exp) {
                        throw new Exception(string.Format("DryRun CRC mismatch at sector {0} (0x{1:X6}): chip=0x{2:X8} backup=0x{3:X8}",
                            s, s * SECTOR, crcs[s], exp));
                    }
                    matched++;
                }
                Console.WriteLine(string.Format("DRY-RUN OK: {0}/512 sectors match stock backup CRC32.", matched));
                return;
            }

            // Step F: Pre-read CRCs, guard bootloader & NVRAM, then Atomic Commit-Last Flash
            uint[] preCrcs = ReadAllFlashCrcsWithRetry(ref h, devicePath, svc);
            for (int s = 0; s < 14; s++) {
                uint exp = Crc32(bak, s * (int)SECTOR, (int)SECTOR);
                if (preCrcs[s] != exp) throw new Exception(string.Format("PRE-FLASH GUARD FAILED bootloader sector {0} (0x{1:X6})", s, s * SECTOR));
            }
            for (int s = 508; s < 512; s++) {
                uint exp = Crc32(bak, s * (int)SECTOR, (int)SECTOR);
                if (preCrcs[s] != exp) throw new Exception(string.Format("PRE-FLASH GUARD FAILED NVRAM sector {0} (0x{1:X6})", s, s * SECTOR));
            }
            Console.WriteLine("PRE-FLASH GUARD OK: bootloader=14/14, nvram=4/4.");

            uint totalSec = (endOffset - startOffset) / SECTOR;
            bool allMatch = true;
            for (uint s = 0; s < totalSec; s++) {
                uint addr = startOffset + s * SECTOR;
                if (preCrcs[addr / SECTOR] != Crc32(img, (int)addr, (int)SECTOR)) {
                    allMatch = false;
                    break;
                }
            }
            if (allMatch) {
                Console.WriteLine(string.Format("ALL {0}/{0} firmware sectors already match image on-chip (0 writes needed).", totalSec));
            } else {
                uint written = 0, unchanged = 0;
                byte[] secBuf = new byte[SECTOR];

                if (startOffset == WRITABLE_LO && endOffset > WRITABLE_LO + SECTOR) {
                    // 1. Invalidate 0x00E000 FIRST (all 0xFF) so interrupted flash stays in ROM recovery
                    byte[] erasedSec = new byte[SECTOR];
                    for (int i = 0; i < erasedSec.Length; i++) erasedSec[i] = 0xFF;
                    uint erasedCrc = Crc32(erasedSec, 0, (int)SECTOR);
                    if (preCrcs[14] != erasedCrc) {
                        Console.WriteLine("Step F1: Invalidating header sector 0x00E000 (atomic commit-last safety)...");
                        string st0 = FlashSectorWithRetry(ref h, devicePath, svc, WRITABLE_LO, erasedCrc, erasedSec);
                        if (st0 != "ok" && st0 != "unchanged") {
                            throw new Exception(string.Format("Op.FlashSector invalidate failed at 0x{0:X6}: {1}", WRITABLE_LO, st0));
                        }
                    } else {
                        Console.WriteLine("Step F1: Header sector 0x00E000 already erased (0xFF).");
                    }

                    // 2. Flash body [0x00F000 .. endOffset), skipping matching preCrcs
                    for (uint s = 1; s < totalSec; s++) {
                        uint addr = startOffset + s * SECTOR;
                        uint secIdx = addr / SECTOR;
                        uint secCrc = Crc32(img, (int)addr, (int)SECTOR);
                        if (preCrcs[secIdx] == secCrc) {
                            unchanged++;
                        } else {
                            Array.Copy(img, (int)addr, secBuf, 0, (int)SECTOR);
                            string st = FlashSectorWithRetry(ref h, devicePath, svc, addr, secCrc, secBuf);
                            if (st == "ok") written++;
                            else if (st == "unchanged") unchanged++;
                            else throw new Exception(string.Format("Op.FlashSector failed at 0x{0:X6}: {1}", addr, st));
                        }
                        if (((s + 1) % 32) == 0 || (s + 1) == totalSec) {
                            Console.WriteLine(string.Format("Progress: {0}/{1} body sectors (written={2}, unchanged={3})",
                                s, totalSec - 1, written, unchanged));
                        }
                    }

                    // 3. Verify body [0x00F000 .. endOffset) BEFORE committing 0x00E000
                    uint[] midCrcs = ReadAllFlashCrcsWithRetry(ref h, devicePath, svc);
                    for (uint s = 1; s < totalSec; s++) {
                        uint addr = startOffset + s * SECTOR;
                        uint secIdx = addr / SECTOR;
                        uint exp = Crc32(img, (int)addr, (int)SECTOR);
                        if (midCrcs[secIdx] != exp) {
                            throw new Exception(string.Format("MID-FLASH VERIFY FAILED body sector {0} (0x{1:X6})", secIdx, addr));
                        }
                    }
                    Console.WriteLine(string.Format("Step F3: Body verified ({0}/{1} sectors CRC32 OK). Committing 0x00E000 LAST...", totalSec - 1, totalSec - 1));

                    // 4. Commit 0x00E000 (FIRM header) LAST
                    Array.Copy(img, (int)WRITABLE_LO, secBuf, 0, (int)SECTOR);
                    uint hdrCrc = Crc32(secBuf, 0, (int)SECTOR);
                    string stHdr = FlashSectorWithRetry(ref h, devicePath, svc, WRITABLE_LO, hdrCrc, secBuf);
                    if (stHdr == "ok") written++;
                    else if (stHdr == "unchanged") unchanged++;
                    else throw new Exception(string.Format("Op.FlashSector commit header failed at 0x{0:X6}: {1}", WRITABLE_LO, stHdr));
                } else {
                    for (uint s = 0; s < totalSec; s++) {
                        uint addr = startOffset + s * SECTOR;
                        uint secIdx = addr / SECTOR;
                        uint secCrc = Crc32(img, (int)addr, (int)SECTOR);
                        if (preCrcs[secIdx] == secCrc) {
                            unchanged++;
                        } else {
                            Array.Copy(img, (int)addr, secBuf, 0, (int)SECTOR);
                            string st = FlashSectorWithRetry(ref h, devicePath, svc, addr, secCrc, secBuf);
                            if (st == "ok") written++;
                            else if (st == "unchanged") unchanged++;
                            else throw new Exception(string.Format("Op.FlashSector failed at 0x{0:X6}: {1}", addr, st));
                        }
                        if (((s + 1) % 32) == 0 || (s + 1) == totalSec) {
                            Console.WriteLine(string.Format("Progress: {0}/{1} sectors (written={2}, unchanged={3})",
                                s + 1, totalSec, written, unchanged));
                        }
                    }
                }
            }

            // Step G: Full 512-sector on-chip CRC32 verify
            uint[] postCrcs = ReadAllFlashCrcsWithRetry(ref h, devicePath, svc);
            int blOk = 0, fwOk = 0, nvOk = 0;
            for (int s = 0; s < 512; s++) {
                uint addr = (uint)s * SECTOR;
                if (addr < WRITABLE_LO) {
                    uint exp = Crc32(bak, (int)addr, (int)SECTOR);
                    if (postCrcs[s] != exp) throw new Exception(string.Format("POST VERIFY FAILED bootloader sector {0}", s));
                    blOk++;
                } else if (addr >= WRITABLE_HI) {
                    uint exp = Crc32(bak, (int)addr, (int)SECTOR);
                    if (postCrcs[s] != exp) throw new Exception(string.Format("POST VERIFY FAILED NVRAM sector {0}", s));
                    nvOk++;
                } else if (addr >= startOffset && addr < endOffset) {
                    uint exp = Crc32(img, (int)addr, (int)SECTOR);
                    if (postCrcs[s] != exp) throw new Exception(string.Format("POST VERIFY FAILED firmware sector {0} (0x{1:X6})", s, addr));
                    fwOk++;
                }
            }
            Console.WriteLine(string.Format("POST-FLASH CRC32 VERIFIED: bootloader={0}/14, firmware={1}/{2}, nvram={3}/4",
                blOk, fwOk, totalSec, nvOk));

            // Step H: Op::Boot
            if (!noBoot) {
                byte[] bootArgs = new byte[128];
                BitConverter.GetBytes(SVC_MAGIC).CopyTo(bootArgs, 0);
                BitConverter.GetBytes((uint)Op.Boot).CopyTo(bootArgs, 4);
                WriteMem(h, ARGS, bootArgs);
                try {
                    byte[] raw = new byte[64];
                    SendScsi(h, MakeCdb(10, 0, ENTRY), 16, 1, raw, 3);
                    uint[] bw = ParseWords16(raw);
                    uint stIdx = bw[2];
                    string stName = (stIdx < STATUS.Length) ? STATUS[stIdx] : ("unknown_" + stIdx);
                    uint f23 = bw[3], f00 = bw[4], f20 = bw[5];
                    Console.WriteLine(string.Format("Op.Boot returned status={0} (f23=0x{1:X2}, f00=0x{2:X2}, f20=0x{3:X2})",
                        stName, f23, f00, f20));
                    if (stIdx == 10 && (f23 & 0xC0u) == 0x00u && (f00 & ~0xC0u) == 0x08u) {
                        Console.WriteLine(string.Format("Recovery flags clear; triggering PMU reset (PMU[0x20]=0x{0:X2})...", f20 | 0x80u));
                        try {
                            CallSvc(h, Op.PmuWrite, 0x20u, f20 | 0x80u, 0u, null, 3, out stName);
                        } catch (Exception ex2) {
                            Console.WriteLine("PMU reset triggered USB disconnect (" + ex2.Message + ")");
                        }
                    } else {
                        Console.WriteLine("Manual power-cycle needed.");
                    }
                } catch (Exception ex) {
                    Console.WriteLine("Op.Boot triggered clean USB reset/disconnect (" + ex.Message + ")");
                }
            }
        } finally {
            CloseHandle(h);
        }
    }
}
'@

Add-Type -TypeDefinition $code -Language CSharp
Write-Host "Device: $DevicePath | Image: $ImagePath | Range: 0x$($StartOffset.ToString('X6'))..0x$($EndOffset.ToString('X6')) | DryRun=$DryRun"
[SlFlasher]::Run($DevicePath, $ImagePath, $BackupPath, $SvcPath, $StartOffset, $EndOffset, [bool]$DryRun, [bool]$NoBoot)

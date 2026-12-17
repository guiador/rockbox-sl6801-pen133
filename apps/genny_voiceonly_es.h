/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef __GENNY_VOICEONLY_ES_H__
#define __GENNY_VOICEONLY_ES_H__

#include "lang.h"

static const char * const genny_voiceonly_es[] = {
    "cero",                     /* 0x8001 VOICE_ZERO */
    "uno",                      /* 0x8002 VOICE_ONE */
    "dos",                      /* 0x8003 VOICE_TWO */
    "tres",                     /* 0x8004 VOICE_THREE */
    "cuatro",                   /* 0x8005 VOICE_FOUR */
    "cinco",                    /* 0x8006 VOICE_FIVE */
    "seis",                     /* 0x8007 VOICE_SIX */
    "siete",                    /* 0x8008 VOICE_SEVEN */
    "ocho",                     /* 0x8009 VOICE_EIGHT */
    "nueve",                    /* 0x800a VOICE_NINE */
    "diez",                     /* 0x800b VOICE_TEN */
    "once",                     /* 0x800c VOICE_ELEVEN */
    "doce",                     /* 0x800d VOICE_TWELVE */
    "trece",                    /* 0x800e VOICE_THIRTEEN */
    "catorce",                  /* 0x800f VOICE_FOURTEEN */
    "quince",                   /* 0x8010 VOICE_FIFTEEN */
    "dieciséis",                /* 0x8011 VOICE_SIXTEEN */
    "diecisiete",               /* 0x8012 VOICE_SEVENTEEN */
    "dieciocho",                /* 0x8013 VOICE_EIGHTEEN */
    "diecinueve",               /* 0x8014 VOICE_NINETEEN */
    "veinte",                   /* 0x8015 VOICE_TWENTY */
    "treinta",                  /* 0x8016 VOICE_THIRTY */
    "cuarenta",                 /* 0x8017 VOICE_FORTY */
    "cincuenta",                /* 0x8018 VOICE_FIFTY */
    "sesenta",                  /* 0x8019 VOICE_SIXTY */
    "setenta",                  /* 0x801a VOICE_SEVENTY */
    "ochenta",                  /* 0x801b VOICE_EIGHTY */
    "noventa",                  /* 0x801c VOICE_NINETY */
    "cien",                     /* 0x801d VOICE_HUNDRED */
    "mil",                      /* 0x801e VOICE_THOUSAND */
    "millón",                   /* 0x801f VOICE_MILLION */
    "mil millones",             /* 0x8020 VOICE_BILLION */
    "menos",                    /* 0x8021 VOICE_MINUS */
    "más",                      /* 0x8022 VOICE_PLUS */
    "milisegundos",             /* 0x8023 VOICE_MILLISECONDS */
    "segundo",                  /* 0x8024 VOICE_SECOND */
    "segundos",                 /* 0x8025 VOICE_SECONDS */
    "minuto",                   /* 0x8026 VOICE_MINUTE */
    "minutos",                  /* 0x8027 VOICE_MINUTES */
    "hora",                     /* 0x8028 VOICE_HOUR */
    "horas",                    /* 0x8029 VOICE_HOURS */
    "kilohercios",              /* 0x802a VOICE_KHZ */
    "decibelios",               /* 0x802b VOICE_DB */
    "por ciento",               /* 0x802c VOICE_PERCENT */
    "miliamperios hora",        /* 0x802d VOICE_MILLIAMPHOURS */
    "píxeles",                  /* 0x802e VOICE_PIXEL */
    "por segundo",              /* 0x802f VOICE_PER_SEC */
    "hercios",                  /* 0x8030 VOICE_HERTZ */
    "kilobits por segundo",     /* 0x8031 VOICE_KBIT_PER_SEC */
    "a",                        /* 0x8032 VOICE_CHAR_A */
    "be",                       /* 0x8033 VOICE_CHAR_B */
    "ce",                       /* 0x8034 VOICE_CHAR_C */
    "de",                       /* 0x8035 VOICE_CHAR_D */
    "e",                        /* 0x8036 VOICE_CHAR_E */
    "efe",                      /* 0x8037 VOICE_CHAR_F */
    "ge",                       /* 0x8038 VOICE_CHAR_G */
    "hache",                    /* 0x8039 VOICE_CHAR_H */
    "i",                        /* 0x803a VOICE_CHAR_I */
    "jota",                     /* 0x803b VOICE_CHAR_J */
    "ka",                       /* 0x803c VOICE_CHAR_K */
    "ele",                      /* 0x803d VOICE_CHAR_L */
    "eme",                      /* 0x803e VOICE_CHAR_M */
    "ene",                      /* 0x803f VOICE_CHAR_N */
    "o",                        /* 0x8040 VOICE_CHAR_O */
    "pe",                       /* 0x8041 VOICE_CHAR_P */
    "cu",                       /* 0x8042 VOICE_CHAR_Q */
    "erre",                     /* 0x8043 VOICE_CHAR_R */
    "ese",                      /* 0x8044 VOICE_CHAR_S */
    "te",                       /* 0x8045 VOICE_CHAR_T */
    "u",                        /* 0x8046 VOICE_CHAR_U */
    "uve",                      /* 0x8047 VOICE_CHAR_V */
    "uve doble",                /* 0x8048 VOICE_CHAR_W */
    "equis",                    /* 0x8049 VOICE_CHAR_X */
    "ye",                       /* 0x804a VOICE_CHAR_Y */
    "zeta",                     /* 0x804b VOICE_CHAR_Z */
    "punto",                    /* 0x804c VOICE_DOT */
    ",",                        /* 0x804d VOICE_PAUSE */
    "archivo",                  /* 0x804e VOICE_FILE */
    "carpeta",                  /* 0x804f VOICE_DIR */
    "audio eme pe",             /* 0x8050 VOICE_EXT_MPA */
    "configuración",            /* 0x8051 VOICE_EXT_CFG */
    "pantalla de reproducción", /* 0x8052 VOICE_EXT_WPS */
    "complemento",              /* 0x8053 VOICE_EXT_ROCK */
    "fuente",                   /* 0x8054 VOICE_EXT_FONT */
    "marcador",                 /* 0x8055 VOICE_EXT_BMARK */
    "firmware",                 /* 0x8056 VOICE_EXT_AJZ */
    "teclado",                  /* 0x8057 VOICE_EXT_KBD */
    "hoja de pistas",           /* 0x8058 VOICE_EXT_CUESHEET */
    "marcador",                 /* 0x8059 VOICE_BOOKMARK_SELECT_INDEX_TEXT */
    "de",                       /* 0x805a VOICE_OF */
    "unidades por ciclo",       /* 0x805b VOICE_PM_UNITS_PER_TICK */
    "en punto",                 /* 0x805c VOICE_OCLOCK */
    "pe eme",                   /* 0x805d VOICE_PM */
    "a eme",                    /* 0x805e VOICE_AM */
    "cero",                     /* 0x805f VOICE_OH */
    "editar",                   /* 0x8060 VOICE_EDIT */
    "espacio",                  /* 0x8061 VOICE_BLANK */
    "lista vacía",              /* 0x8062 VOICE_EMPTY_LIST */
    "pantalla rápida",          /* 0x8063 VOICE_QUICKSCREEN */
    "aceptar",                  /* 0x8064 VOICE_OK */
    "barra",                    /* 0x8065 VOICE_CHAR_SLASH */
    "barra de estado",          /* 0x8066 VOICE_EXT_SBS */
    "pista para mover",         /* 0x8067 VOICE_TRACK_TO_MOVE */
    "en cola",                  /* 0x8068 VOICE_QUEUED */
    "pista dañada",             /* 0x8069 VOICE_BAD_TRACK */
    "moviendo pista",           /* 0x806a VOICE_MOVING_TRACK */
    "tiempo terminado",         /* 0x806b VOICE_PLAYTIME_DONE */
    "modo absoluto",            /* 0x806c VOICE_PITCH_ABSOLUTE_MODE */
    "modo de semitono",         /* 0x806d VOICE_PITCH_SEMITONE_MODE */
    "estiramiento de tiempo",   /* 0x806e VOICE_PITCH_TIMESTRETCH_MODE */
    "reproductor",              /* 0x806f VOICE_PLAYER */
    "ajedrez",                  /* 0x806d VOICE_GNUCHESS */
    "marcado",                  /* 0x806e VOICE_MARKED */
    "desmarcado",               /* 0x806f VOICE_UNMARKED */
    "blancas",                  /* 0x8070 VOICE_WHITE */
    "negras",                   /* 0x8071 VOICE_BLACK */
    "jaque",                    /* 0x8072 VOICE_CHESSBOX_CHECK */
    "captura",                  /* 0x8073 VOICE_CHESSBOX_CAPTURES */
    "enroque",                  /* 0x8074 VOICE_CHESSBOX_CASTLE */
    "corto",                    /* 0x8075 VOICE_CHESSBOX_KINGSIDE */
    "largo",                    /* 0x8076 VOICE_CHESSBOX_QUEENSIDE */
    "peón",                     /* 0x8077 VOICE_PAWN */
    "caballo",                  /* 0x8078 VOICE_KNIGHT */
    "alfil",                    /* 0x8079 VOICE_BISHOP */
    "torre",                    /* 0x807a VOICE_ROOK */
    "dama",                     /* 0x807b VOICE_QUEEN */
    "rey",                      /* 0x807c VOICE_KING */
    "prueba de batería ya en ejecución", /* 0x807d VOICE_BATTERY_BENCH_IS_ALREADY_RUNNING */
    "teclas de prueba de batería",       /* 0x807e VOICE_BAT_BENCH_KEYS */
    "",                         /* 0x807f VOICE_NUMERIC_TENS_SWAP_SEPARATOR */
    "archivo de voz inválido",  /* 0x8080 VOICE_INVALID_VOICE_FILE */
    "español"                   /* 0x8081 VOICE_LANG_NAME */
};

_Static_assert(sizeof(genny_voiceonly_es) / sizeof(genny_voiceonly_es[0]) ==
               (LANG_LAST_VOICEONLY_INDEX_IN_ARRAY - VOICEONLY_DELIMITER - 1),
               "genny_voiceonly_es count must match VOICEONLY enum");

#endif /* __GENNY_VOICEONLY_ES_H__ */

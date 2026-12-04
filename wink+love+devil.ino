#include <Wire.h>
#include <math.h>
#include <avr/pgmspace.h>
#include <Leanbot.h>

// ============================================================
//  Dasai Mochi - 1.3" OLED 128x64 (Raw I2C, Tanpa Library Berat)
//  Board: Arduino UNO (Leanbot)
// ============================================================

// ---- Konfigurasi OLED ----
#define OLED_ADDR   0x3C
#define SCREEN_W    128
#define SCREEN_H    64
#define COL_OFFSET  0        // Ubah ke 2 jika layar bergeser (chip SH1106)

// ---- Proporsi Ekspresi Hati ----
#define EYE_LX      34
#define EYE_RX      94
#define EYE_CY      32
#define MOUTH_Y     48
#define HEART_W     28
#define HEART_H     25

// ---- Pengaturan Interaksi Sentuh ----
#define DEBOUNCE_MS     40
#define TAP_TIMEOUT_MS  1200  // Batas waktu antar ketukan

uint8_t oledBuf[SCREEN_W * SCREEN_H / 8];
bool gDirty = true;

// ================= DATA BITMAP (RLE + BASE64) =================
#define WINK_FRAME_COUNT 27
#define WINK_TOTAL_MS    4920
const uint16_t wink_off[27] PROGMEM   = { 0, 208, 400, 592, 768, 944, 1136, 1320, 1488, 1572, 1736, 1904, 2084, 2256, 2420, 2600, 2784, 2960, 3152, 3348, 3580, 3804, 4028, 4260, 4488, 4688, 4900 };
const uint16_t wink_delay[27] PROGMEM = { 1800, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120, 120 };
const char wink_b64[] PROGMEM =
"kAAJgAHAAYABwAaAOQAEgBHAAYAYAAHgAfAB/AL+F/8B/gH8AeAwAAH+Gv8B/gLwEgAB/B//MAAf/xEAAR8Bfx7/MAAd/wEf"
"AQMTAAEDAQcBDwEfAj8Cfw//An8DPwEPAQMKAAF4AfgB/AP4A/AJ4ATwA/gB/AH4ATgKAAEBAQcBDwEfEj8CHwIPAQcBAUAA"
"AwECAw0HAgMDAbUAHAAFgA3ABIAoAAGAAsAD4AzwA+ACwAKAIgABgAHgAvgD/hf/AfwB+AHgIwABfxr/AvwB8AHAHQABfyH/"
"IwABBx3/HgABBwJ/Hv8PABCABQABAQEPAn8U/wJ/AT8BHwEHIQABAQEDAQcBDwIfDz8EHwIPAQcBAQsAAQwBDgIPAR8GDwcH"
"AwMBAQsADAH/AJMAGwADgATADOAEwAGAJQABgALgA/AN+APwAuACwAGAIgAB4AH4Av4b/wH8AeAiAAEHGv8B/gH8AfgBwB4A"
"AT8h/yIAAQMBPxz/HwABAwEfAT8c/wF/AR8KAAGAAcAD4AHwAvgIeAI4CAABAwEPAh8CPwx/BD8DHwIPAQckAAEBAwMOBwUD"
"AQEPAAQB/wC7AA==FwADgAPAA+AR8AHgAcABgCEAAXAC/AP+DP8D/gL8AvgB8AHgAcABgCIAAcAB/AH+Hf8B/AHgIAAc/wH+"
"AfggAAE/IP8BBxQAAoAEwAOABAABAQEfAj8BfxX/AX8BPwEfIQABAQEDAg8BHw4/BR8DDwIHAQMBARUACAcCA/8A/wAvAA=="
"FgABgAPAAuAE8A34A/AB4AHAIgAB/AL+EP8C/gP8AfgC8AHAAYAiAAHwAf4e/wH4IAABARz/Af4B8CAAAQ8e/wF/AR8TAAKA"
"B8ABgAUAAQcBDwEfAz8UfwI/AR8iAAEDAQcCDw0fAw8EBwMDAQEVAAEGAR8BPwp/ATwBGP8A/wAtAA==FAACgALAAuAD8Af4"
"BPwG+AHwAeABwCAAAfwC/hP/Af4D/AL4AfABwAGAIgAB+AH+Hf8B/h8AAQEBDx3/Af4BwCAAAQ8BPxv/AX8BPwEfDwABgAfA"
"AYAKAAEBAQcBDwMfFD8CHwEPAQMiAAEBAQMCBwkPBgcDAwIBEgAB/AH+C/8BOHMAAQEIAwIB/wC3AA==EwABgALAAuAE8AX4"
"BvwG+AHwAcABgCAAAf4V/wH+A/wB+AHwAeABgCIAAcAB/h7/AfwfAAEfHf8B/gHgIAABAwE/Gf8CfwE/AR8BDwEHBwABwATg"
"B/AC4ALACgABAQEDAQcCDwYfCj8GHwEPAQcBAyMAAQEBAwoHBgMDAQ8AAQELAwQB/wD/ADsAFQACgATABeAM8AHgAcAgAAL8"
"Df4I/AP4AvAB4AHAIwAB8AH8Av4b/wH+AfgeAAEHAT8c/wH+AfAhAAEPAT8X/wJ/Aj8BHwEPAQcBAQUAARABGAI4ARgHHAIY"
"DQABAQIDAgcDDw8fAw8CBwEDAQEkAAEBDgMDAf8A/wBeAA==/wAaAAGABcAF4APwAfgCeAE4ARgJAAEYAhwJHgEODAABAQMH"
"Aw8PHwMPAgcBAigAAQQLBwQDAwH/AP8AXQA=EwADgAPAAuAL8AHgAcABgB8AAfwD/gn/Cf4F/AHwAeABgCUAAeAB+AH8A/4Y"
"/wH4HgABDwE/HP8B/CQAAQcBHxn/AX8CPwEPDAABMAI4ATwHHgEMCQABAQEDAgcFDwwfAw8CBwEDKAACAwMHBA8GBwQDAwH/"
"AP8AXgA=DQADgAXAAuAG8ALgAcABgCAAAf4Y/wH+AfwB8AHAAYApAAH4Av4X/wH4AfAdAAEPAX8c/ykAGv8BfwE/DQABgAbA"
"AYALAAIDAwcCDwEfAQ8LHwMPAgcCASoAAQMBBwIPCx8DDwMHAgMBAQ8AAX8I/wF/AT4BHHcABAH/AMoADQADgAPABOAB8ATg"
"AsAgAAH+GP8B/gH8AfgB4CsAAfAB+AH8Av4U/wH+AfAdAAEPAX8c/yoAGv8BPwcAAYADwAHgBMAPAAEBAQMDBwIPEB8CDwEH"
"AQMBASsAAQMBBwIfAz8CfwQ/BB8CDwIHAgMBAQkAAQ8BHwE/BH8CPwEfAQT/AP8ATwA=DgAFgAbAAYAgAAH8Af4Y/wH+AfwB"
"8AHALAABgAHwAvgB/AL+EP8B/gH4AeAcAAEPAR8c/wH+KwABHxn/AT8FAAPABuADwAGADAABAQEHAg8EHws/BR8CDwEHAQEs"
"AAEDAQ8BHwE/Cn8CPwQfAQ8CBwEDAQEGAAwDAQH/AP8AUQA=DgAIgCEAAfwB/hj/Af4B/AH4AfABwC0AAeAB8AL4AfwD/g3/"
"Af4B/AHwAYAbAAEfHv8BcCsAAR4Z/wgAB8ACgAwAAQMBBwEPAx8PPwUfAQ8BBwEDLQABAwEPAR8Cfwj/A38CPwIfAg8BBwED"
"BwACAwkHAQP/AP8AVAA=EAABgCMAAfgB/AH+F/8B/gH8AeAwAAGAAcAC8AL4AvwC/gj/Av4B+AHwAcABgBsAHv8B/C0AGf8B"
"fBsAAQEBBwIfAj8MfwQ/Ax8CDwEHAQMBAS0AAQMBBwEfAn8M/wN/AT8BHwEPAQcBAwkAAgwB/wH+A/8C/gL8AfhYAAgBGAAF"
"Af8A1gA=MQAB8AH4AfwB/hX/Af4B/AH4AeABgDMAAYABwAHgA/AI+AHwAeABgB4AHv8B+DAAE/8B/gH4AYAcAAEDAR8BPwF/"
"E/8CfwI/Ah8BBzAAAX8T/wF/AR8JAAGAAcAI4AHAA4AKAA4BPQABAwEHCg8CBwIDAQENAAIDAgcH/wJ/AT8BHHYABQH/AFcA"
"LQABwALwAfgC/AL+Ef8B/gH8AfgB8AHAAYA4AAKACMACgB0AAT8e/wH8AfAyAAL+Dv8B/gH4AYAbAAEHAQ8BPxr/AX8CPzIA"
"E/8B/AHgHQABAQIDDAcFAwIBOAACDwE/BH8D/wR/Aj8BHwEPAQcBAwkAAXgB/gj/Af4BfHYACAH/AFoAKgABgAHAAuAC8AL4"
"BPwH/gH/Bf4C/AH4AfABwAGAYQAg/wH8AeA0AAHwAvgC/Aj+AfwB+AHgAYAaAAEfAT8g/zMAEf8B/AHAGwACAwEHAQ8BHwI/"
"B38DPwUfAw8CBwIDAQE0AAE/AX8R/wF/AQgHAAJwAXgBfAU8AxwBDFkAAQEBAwIHAw8FBwIDAgH/AG8AKgABgAHAAuAD8AP4"
"DvwC+AHwAeABwGEAAXgf/wH8AfABwDUAAcAC4AHwAvgG/AL4AeABgBkAAQcBPyD/AfwBwDMAEP8B/gHwGgABAwEHAh8BPwJ/"
"Dv8EfwI/Ah8BDwEHAQM0ABP/AfwB4AYAAcAB4AHwAnACeAU8AxxXAAEBAgcBDwEfBz8CHwIPAgcBAf8AbQA=KgABgALAA+AE"
"8AL4CvwC+AHwAeABwAGAYQABOAH+Hv8B/AHwAYA2AALAAuAB8Af4AfAB4AHAGQABBwE/IP8B/gHgNAAP/wH8AfABgBkAAQMB"
"BwEfAT8CfxT/A38BPwIfAQc0ABL/AfwB8AGABgABgALAA/AB+AF4AnwEPAIcBwADAQgDBAE/AAEBAQMBBwEfAj8CfwP/A38D"
"PwEfAQ8BBwEDBgABAQIDAgH/AGEAKgABgALAA+AE8AP4CfwB+ALwAeABwAGAYQABMAH+Hv8B/AHwAYA2AALAAuAB8Af4AfAB"
"4AHAGQABBwEfIP8B/gHgNAAP/wH8AfABgBkAAQMBBwEfAj8BfxP/BH8BPwEfAQ8BBzQAEv8B/AHgAYAGAAGAAsAD8AN4BTwC"
"HAgAAgEIAwQBPwABAQEDAQcBHwI/An8D/wN/Az8BHwEPAQcBAwYABQH/AGEAKgABgALAA+AE8AP4CfwB+ALwAeABwAGAYQAB"
"MAH+Hv8B/AHwAYA2AALAAuAB8Af4AfAB4AHAGQABBwEfIP8B/gHgNAAP/wH8AfABgBkAAQMBBwEfAj8BfxT/A38CPwEfAQc0"
"ABL/AfwB8AGABgABgALAA/ACeAF8BTwCHAcAAQELAwQBPgABAQEDAQcCHwE/An8D/wN/Az8BHwEPAQcBAQYABQH/AGEAKgAB"
"gALAA+AE8AP4CfwB+ALwAeABwGIAAbgB/h3/Af4B/AHwAYA2AALAAuAB8Aj4AeABwBkAAR8BPyD/Af4B4DQAD/8B/AHgAYAZ"
"AAEDAQcBHwE/An8T/wR/AT8CHwEHNAAS/wH8AeAHAAGAAsAD8AH4AngBfAQ8ARwBGAcAAwEIAwQBPwABAQEDAQcBHwI/AX8E"
"/wN/Az8BHwEPAQcBAQYAAQEBAwMB/wBhAA==KgABgALAA+AD8AP4CvwB+ALwAeABwAGAYQABMAH+Hf8B/gH4AeABgDYAAsAD"
"4Af4AfAB4AGAGQABDwE/IP8B/gHgNAAP/wH8AeABgBkAAQMBBwEfAT8CfxP/BH8BPwEfAQ8BBzQAEv8B/AHgAYAGAAGAAsAD"
"8AN4BTwBHAEYBwADAQgDAwFAAAEBAQMBBwEfAj8CfwP/An8EPwEfAQ8BBwEBBgAFAf8AYQA=tQADgAzAA4BkAAHgAfAB+AT+"
"F/8B/gH4AfABwDQAAoABwAPgAfAI+ALgAYAYAAEHAR8g/wH+AeAxABP/Af4B8AGAFwABAQEHAQ8BPwF/HP8BPzEAAQEBBwEP"
"AT8BfxH/AXwHAALgBvAC+AJ4AjgBEAYAAQEBAwIHDw8EBwEDAgE5AAIBAQMHBwMDAgGVAAQEAQZRAA==kQAQgDoAAoAEwA7g"
"BMABgBUAAfAB+AL+F/8C/gH8AfAxAAH+HP8B/AH4AeAPAAEfH/8B+DAAAQEBPx7/Af4PAAEDAR8Cfxz/JAACgAwAAX8c/wEf"
"AQMTAAEBAQMBBwQPAh8LPwMfAw8BBwEDCwABBAEeAz4BfgL+A/wH+AL8Av4BfgF/Az8BHwEOCwABAQIDAwcODwQHAgMBAf8A"
"CgA=kAAGgAvAA4A3AAGABMAP4APAAYAWAAHAAfAB/AL+GP8B/gH4AcAvAAH8G/8B/gH8AfABwBEAH/8B4C8AAQ8f/xEAAR8B"
"fx3/MQAd/wE/AQMTAAEBAQMCDwEfAj8OfwU/AR8BDwEHCwABPAF8A/wD+AzwAvgC/AH+AX4BPgEYCgABAQEHAw8DHws/BB8C"
"DwEHAQMBAUIABQEJAwUBtgA="
;

#define DEVIL_FRAME_COUNT 20
#define DEVIL_TOTAL_MS    2190
const uint16_t devil_off[20] PROGMEM   = { 0, 204, 564, 940, 1304, 1660, 2020, 2520, 3032, 3512, 4032, 4568, 5088, 5528, 5740, 5952, 6144, 6360, 6464, 6672 };
const uint16_t devil_delay[20] PROGMEM = { 100, 80, 80, 80, 80, 100, 120, 120, 120, 120, 120, 120, 100, 90, 90, 90, 90, 100, 110, 280 };
const char devil_b64[] PROGMEM =
"kQARgDkAAoATwAKAFwABwAHgAfgB/AH+F/8B/gH8AeAwAAH+Gv8B/gH4AfATAB//MAAf/xIAAT8e/zAAHf8BPwEHEwABAQIH"
"AR8CPwJ/D/8DfwE/AR8BDwEHCgABcAX4A/AD4AHABuAD8AL4AvwB+AE4CgABAwEHAQ8BHwQ/B38IPwIfAQ8BBwEBQAADAQID"
"DgcBAwMBtQA=/wARAALAAuAB8AH4AvwM/gHyAfAB4ALANAACBgEPAR8J/wH9AfgF8AH4AvwC/gH8AfgB8AFgEQACGAE8AX4W"
"/wHnAeMBwQGANAABBAEMAR8BPxX/AfsB+QHwAeABwBAAAjABeAF8Af4V/wHPAccBgwEBNAABDAEcAT4BPwF/Ff8B8wHhAsAQ"
"AAEgAXAB8AH4AfwG/wN/Cf8BfwE/AR8BDwIHAQMZAAGAAcAE4ALAAYASAAIYATwBfgH+BP8BfwE/Ah8CPwF/BP8CfwE/AR8B"
"DwIHAQMBARUAAQEDAwEBBwABAQMDAQEaAAJgAvgB/AH+Bf8CfwE/AR8BDwIHFwABAQsAAQFNAAEBBQMBATwA/wAGAAHgAfAB"
"+AL8CPgC8AHgA2ABQEcAAoABwAGAAcACgAPwBPgL/AwAAQ8BLgHvGP8D/gH8AvQF8ATgAcABgB0AAkAE4AH4AfAE+AH6Af4W"
"/wV/ATsBAwEBDAABgAEAAwECDwEfBT8BXxL/A98CXwIfAh4BDgEGHgABAwMPAh8BLwE/An8P/wR/Aj8EDwEHAQMEAAGADQAB"
"AQEDAhgBMAJwAWABIAcACQEBAweBAQABIAMwATgDMAEgBYAUAAGABMABAAEwAjgBGAI4AxABQALABcEEgQWABMABQAIAAhAB"
"GAIIAQQaAAMBAQMOBwIDAgELAAEBAgMEBwEGAhoDOAJ4BDgBGgEGBAcBAwIBDQADAQwDAgGUAA==/wAGAAFgAfAB+gH+AfoH"
"+APwAuACYAJARgACgALAAoAB0APwA/gK/AH+AfwBuAsAAQ8BPxr/A/4B/AL0BPAE4AHAAoAcAAJAA+AB8Ab4AfoB/hf/BH8B"
"ewEbAQMMAAGAAQADAQMPBT8BXwF/Ev8C3wJfAx8CDgEGHgABAwYPAS8Efwv/BX8CPwUPAQcBAwQAAcANAAEBAQMBCAEYBDAB"
"IAIABYABAAkBBoEBgAGgAzADOAMwAYACwAKAFAABgATAAYABEAEYATgEGAEQAVAIwAmABcABQAEAAxgCDAIGGQACAQMDDAcD"
"AwIBCwABAQIDBAcBEgIaAzgDeAI4ARgBGgEKBQMCAQ0ABAEJAwQBlAA=/wAHAAFgAfgC+gb4A/AD4AFgAkBGAAKABsAD8AT4"
"CvwB3AGQDAABDwFvGP8D/gH8AvQF8APgAsACgBwAAkAD4AHwBvgB+gH+GP8DfwF7ARsBAwwAAYACAAIBAQcCDwUfAV8BfxP/"
"Ad8CXwMfAg4BBh4AAQMBBwUPAS8BPwR/Cf8FfwI/AS8EDwEHAgMEAAHADQABAQEDAQgBGAMwAiACAAWAAQAJAQWBAoABoAQw"
"ATgEMAGAAcADgBQAAYAEwAGAAhAEGAIQAVABQAfACYAEwAJAAQADGAIMAQ4BBhkAAwECAwsHAwMDAQsAAgEFAwECAhoBGAY4"
"AhgBGgEKBQMCAQ0ABAEIAwQBlQA=/wAGAAFgAfAB+AL6B/gD8APgA0BFAAOABcAD8AP4CvwB/gH8AYALAAEHAQ8Bfxj/BP4B"
"/AH0BvAD4AHAAoAcAAFAAcAC4ALwBvgB/hn/BH8BGwEDDAABgAIAAgEBBwIPAR8EPwJ/FP8CXwMfAQ8BDgEGHgABAwEHBQ8B"
"LwR/C/8FfwI/BQ8CAwQAAcANAAEBAQMBCAEYBDABIAIABYABAAkBBoEBgAGgAzACOAMwASACgAHAAoATAAKABMABAAEQARgB"
"OAMYAhABUAFAB8AJgATAAkABAAMYAgwCBhkAAwECAwwHAwMCAQsAAQECAwQHAQICGgEYBzgBGAEaAQoFAwIBDQAEAQkDBAGU"
"AA==EAABwALcAt4B/gPcAdgByAHgBMACgG0AATkBvQP9A/8D/Qb/A/0E/AL4AdADwAGAOwACgAPABuAF6AHgDgACYAYAAQMB"
"FwE/BH8T/wX7Af8B+gP4AfACoAKAHwACgALAAeAD8AL4BfwG/QT/Av0E/wGfAR0BCQ0AAcYC7wHkAcABgAcAAQECBwQPAT8C"
"fxf/A38BNwIHAQYTAAEwBHgBfgH+GP8DfwJ7ARsDAwEBASABMA4AAR4BXgH/Av4C/AHYBMADgBQACYAgAAIDAQcTDwIHAgMB"
"AQIAAsAB4AHwAfQB9wH/AX8BAxAAAQECAwEbAj8BfwG/Bf8C/Q78Df0E/AH4AvAB0AXAAoAFAAKAB8AC0AL4BfwH+AHQCMAB"
"2AH4AfwH/gFeAR8BHgEOGgABAQEDAwcBFwEfBT8CHwEPCQcCAwMBAQACAQEDAwcBHwE/BX8P/wV/BD8BHwILAg8DHxE/AR8B"
"DwEDAgFKAAIDCwcCAwIBMgA=DQABgALcBN4H/gP8AcgFwAKAZwABAQI5Ar0BuwG5Eb0C/QL8AbwBuAGwAdADwAGAMAACgAbA"
"AsgC6ALMAewH7gHIDQAB8AHyAXcBQAcAAQMCBwE3En8MewF6AngBOAEwASAYAAWAAaABsAO4BLwKvQr9Ab0BHQE9AR0BDQwA"
"AYAB7gTvAe4B4AHAAYALAAIBAQMZBwIDAQEXAAEEAwcBFwM/EH8EewE7AhsBCwQDAQEBAAJgAXABeAF7AToJAAEcAfwG/wP+"
"Ad4B3AH8AdwB2AHQI8ACgBYAAoACwAjgDMABgALAAuAD8AH0AfwB/gb/AXcLAAE7AnsBOwG7A3sD+xC7A78DvQK/BL0P/Qb8"
"A/gD8AT4AvwD/g7/Dd8M3gFeAQ4NAAMHAXcU9wv/AX8B/wJ/Af8Ufwx7DvsIuwq/A70CPQE5ARkCARYAAQIBBgMPAR8BPwb/"
"Be8EbwMvBw8Bbw3vCv8R9wF3AScCFwI3BHcI9wN3ATcBFwMHAQMQAA==DgABwAHYDt4D3AHIBsABgEkABMABgBAAAYAGAAEJ"
"AjkGuRG9Av0D/AL4AfAB0ALAAYAmAAKAB8ADyAPMD84NAAHwAfcBdwFwAUAHAAIDAQcCFwE/Dn8QewF6AjgBeBUAAoACoAGw"
"BLgBvA29Av0GvQX9Ab0BPQIdAgEBgAHACQAB6AHuBe8B7APgAcABgAwAAgEDAxAHAgMBARoAAQEBAwUHAhcGPwZ/Az8EHwYH"
"AQMBAQFAAmABcAF4A3sBAwgAAZ0L/wL+At4C3AHYAtANwALQBtgH3AHIBsAEgAwAA4ACwATgBegS4ALsAu4B7wH/Au8B/wXv"
"AW8JAAEDC3sE+xO7Ab8NvQr9Ar0CvAn8B/0I/xDfAd4B3wzeAQ4LAAEDAQcBNxz3Av8C9wT/AX8B/xZ/EnsE+wF7AfsDOwy7"
"Ar8EuwK5AzkBGQIBEQABAgEGAx4BfgL+B/8s7yf3A3cBFwIHAQMOAA==DQAB0AneA9wC2ATAAoBrAAE7AbsBuQG7A7kBvQG5"
"Db0DvAG4AfgB8AHQAsABgDgAAoAGwALgAsgB+AHsAcwD7gHIAcAMAALwAfYGAAEDAgcBPxV/B3sCegN4AXABYB8ABIACoAGw"
"BLgEvAi9Cv0BvQE9AQELAAHAAe4D7wHuAeQBwAoAAgMCBwcPAS8BJwE/ATcBfwh3AzcBFwcHAQMWAAEcATYBdxd/BXsBOwIb"
"AwMBAQEAAXACeAoAARgC/QT/A/4C/AHYAdAEwAOABgAMgAnAAoAeAAWAAYEMAwIBAwACgALAAeAC8AH0Af4F/wEnCwABEwl7"
"CfsPuwO/BL0BvwO9A/0CvQS8A7gDsAjAAdAC8AL4A/wB/gL8Bf8F/hneAc4BDg8AAQMDBwJ3Ffcb/wt/Af8BfwV7Bn8D/wv7"
"CP8BvwH/Ar8DPwEPAQMCARoAAQIBBwEPDR8DDwQHAwMBBwIPAS8BbxbvA/8J9wH/AfcBdwE3CAcDFwc3ARcEBwEDAQESAA=="
"DQABwAHcC94C/AHMAcgD4APAAoBnAAEBAT8BOwS/E70D/AH4AfAB0APAAYAvAAOABsACyAHoA8wFzgLuAc4BzA0AAfAB9wF3"
"AUAHAAEDAgcBNw5/EHsBegJ4ATgBMAEgGAAEgAKgAbADuAS8Dr0F/QK9Aj0BHQENAQELAAHAAe4E7wHsAeACgAsAAQECAxkH"
"AgMBARcAAQYDBwEXAT8BNwF3Dn8CewF/A3sBOwIbAQsEAwEBAQACYAFwAnoBcAkAARwB3QL9Av8B3gH8Af4B3APeAtwB2AHQ"
"IsADgBYAAoADwAfgD8AC4APwAfQB/AH+Bv8B5woAAQMCOwd7BrsB+xK7BL8DvQX9BL0E/QP8A7wBuAL4A/AD+Ab8Af8C/Qj/"
"Cd8C3gXfDd4BDg0AAwcBNxv3Af8B9wT/Fn8CewF/AXsCfwd7DvsQuwO/Ar0CPQE5ARkCARUAAgIBBgIPAR8BDwEvAf8C7wH/"
"B+8FbwIvBg8BLxHvAv8B9wH/FPcBdwMXAjcEdwn3AncBNwEXAgcCAxAADQABwAneA9wB2AXAAoBrAAE5Ab0EuQ+9Af0B/AK8"
"ArgB8AHQAsABgDgAAoAEwAHgAcAB4ALIAegD7APuAcgNAAHwAfIBdgYAAQMCBwE3EH8NewF6A3gBcAIgHgAEgAKgAbACuAa8"
"B70L/QG9AR0BAQsAAYAB7gPvAe4B5AHACgABAQEDAgcGDwIvAT8Efwp3ATcBFwYHAQMWAAEUAT4BfhH/C38CPwEfBAMBAQFg"
"AXgBegoAAb0B/Qb/Av4C/AH4AdADwAOABwABgAEAC4AHwAOAHgAFgAKDDAMCAQIAAoACwALgAfAB5AH+Af8C7wL/AW8LAAEL"
"CnsH+wG7AfsPuwa/Ar0BvwL9BL0B/AO8A7gCsAGQA4AFwAHQAvAC+Ab8BP0B/wL+Et4F3wLeAd8C3gIODwABAwMHAjcc9wf/"
"An8E/xF/CXsO+xC7Aj8BOwEbAQkCARsAAQIBBgEHBQ8CHwgPBAcCAwIAAgcCDwJvE+8F/wv3AXcKBwMXBjcBFwQHAQMBARIA"
"qQABgDMABIAFAAPAAYAFAAPAAYAaAAGAAsAB4AHwAfgB/AL+BP8B/gL8Av4D/wL+AvwB/gT/AZ8BHgEEKAABIAE4AXgB/AH+"
"B/8C/gj/Af4F/wHPAccBggKABeABwAGACAABMAF4AfgB/AH+IP8B7wHHAYMpAAEcATwi/wHzAeMBwQgAARgBPAE+BH8BPwIf"
"AT8a/wH3AeMBwSkAAQ4Bnxr/An8CPwEfAQ8BBwIDEwABBAEPAZ8S/wF/AT8BHwIPAQcBAwIBBwACwAHgAvAE/AH4AXgBMAUA"
"AYACwAHgAfAC+AH8Af4B/AF4ATgBEAUAAgcEDwIHAQMCxxD/AX8BPAE4ARgZAAECAgcDDwIHAgMCBwMPAgcBAwEBEQABAQED"
"AgcBDwIHAwEHAAIBAQMEBwEDAgESAAEBAQMEBwEDAwECAwIHAgMBAY8AkAAGgArAA4A4AAGABMAN4ATAAYAXAAHAAeAB+AH8"
"Af4X/wL+AfgwAAH+Gv8B/gH4AfATAB//MAAf/xIAAR8Bfx3/MAAd/wE/AQcUAAEDAQcBDwEfAT8Dfw7/An8CPwEfAQ8BBwoA"
"ATAB+AH8A/gE8AjgBPAD+AH8AfgBOAoAAQEBBwEPAh8SPwIfAQ8BBwEDQQADAQIDDAcCAwMBtQA=kQAIgAbAA4A5AAKABsAK"
"4ATAAYAXAAHAAeAB+AH8Af4X/wH+AfwB+DAAAf4a/wH+AfgB8BMAH/8wAB//EgABHwF/Hf8wAB3/AX8BHxQAAQcBDwEfAj8C"
"fw//An8CPwEfAQ8BBwoAATAB+AH8A/gD8ArgA/AD+AH8AfgBOAoAAQEBBwEPAh8SPwEfAg8BBwEDQQADAQIDCwcDAwMBtQA="
"kQARgDkAAoAUwAGAFwABgAHgAvgB/hf/Af4B/AHwMAAB/hr/Af4C+BMAH/8wAB//EgABHwF/Hf8wAB3/AT8BAxQAAQMBBwEP"
"AR8CPwJ/Df8CfwM/AR8BDwEDCgABMAX4A/AK4APwBPgBeAE4CgABAQEHAQ8CHxE/Ah8CDwEHAQFBAAMBAwMJBwQDAwG1AA=="
"kQALgALABIA5AAKABsAK4ATAAYAXAAHAAeAB+AH8Af4X/wH+AfwB+DAAAf4a/wH+AvgBgBIAH/8wAB//EgABHwF/Hf8wAB3/"
"AT8BBxQAAQMBBwEPAR8CPwJ/Df8DfwI/AR8BDwEHCgABMAH4AfwD+APwCuAD8AP4AfwB+AE4CgABAQEHAQ8CHxE/Ah8CDwEH"
"AQNBAAMBAgMLBwMDAwG1AA==/wD/AIkAIsAJAAEwAfgB/AP4BPAI4ATwA/gB/AH4ATgJAAFgGOAI8AFwDwADAQMDEgcEAwQB"
"DQADAQIDDAcCAwMBEAAIAQkDCAGMAA==jgACgAPADeAEwAGANQACwAHgEvAC4AHAAYAWAAHAAfAC/hn/Af4B8DAAAf4b/wH8"
"AfgTAB7/AQMwAAE/Hv8SAAEDAT8c/zIAG/8BPwEPAQMUAAIBAQ8BHwM/BH8H/wR/Az8BHwEPAQcLAAEwBfgD8AngBPAD+AH8"
"AfgBeAsAAQMBBwEPAR8RPwIfAg8BB0EAAwECAw4HAgMDAbQAkAADgAHAAYAMwAOANgACgATAD+ADwAGAFgAB4AH4AfwB/hn/"
"Af4B+DAAAf4b/wH8AfgB4BEAIP8wAB//AXwQAAEDAR8Bfx3/MAAc/wF/AT8BDxQAAQEBAwEHAw8CHw0/Ax8DDwEHAQEKAAEY"
"ATwBfgP8A/gK8AP4AvwB/gF+ATwBHAsAAQEBAwEHCw8BHwcPAwcBAwEBRAAIAQIDBgG4AA=="
;

// ================= STATE MACHINE =================
enum FaceMode { M_IDLE, M_HEART, M_DEVIL };
FaceMode gMode = M_IDLE;
unsigned long gT0 = 0;
unsigned long gDur = 0;
int gLastFrame = -1;

// ================= DRIVER OLED RAW I2C =================
void oledCmd(uint8_t c) {
  Wire.beginTransmission(OLED_ADDR);
  Wire.write(0x00);
  Wire.write(c);
  Wire.endTransmission();
}

void oledSend(const uint8_t* d, uint16_t n) {
  // Buffer Wire Arduino UNO maksimal 32 byte (1 control byte + 31 data)
  for (uint16_t i = 0; i < n; i += 16) {
    Wire.beginTransmission(OLED_ADDR);
    Wire.write(0x40);
    for (uint16_t j = 0; j < 16 && (i + j) < n; j++) {
      Wire.write(d[i + j]);
    }
    Wire.endTransmission();
  }
}

void oledShow() {
  for (uint8_t page = 0; page < 8; page++) {
    oledCmd(0xB0 + page);
    oledCmd(0x00 | (COL_OFFSET & 0x0F));
    oledCmd(0x10 | ((COL_OFFSET >> 4) & 0x0F));
    oledSend(&oledBuf[page * SCREEN_W], SCREEN_W);
  }
}

void oledInit() {
  delay(100);
  const uint8_t initSeq[] = {
    0xAE,       // Display OFF
    0x20, 0x00, // Horizontal addressing mode
    0xC8,       // COM output scan direction remapped
    0x40,       // Start line 0
    0xA8, 0x3F, // Multiplex ratio 64
    0xD3, 0x00, // Display offset 0
    0xD5, 0x80, // Clock divide ratio
    0xD9, 0xF1, // Pre-charge period
    0xDA, 0x12, // COM pins hardware config
    0xDB, 0x40, // VCOMH deselect level
    0xA1,       // Segment re-map
    0xA6,       // Normal display (tidak invert)
    0x8D, 0x14, // Enable charge pump
    0x81, 0xCF, // Kontras lebih cerah (0xCF)
    0xA4,       // Output follows RAM
    0xAF        // Display ON
  };
  for (uint8_t i = 0; i < sizeof(initSeq); i++) {
    oledCmd(initSeq[i]);
  }
}

// ================= PRIMITIF GRAFIS =================
inline void px(int x, int y, bool on) {
  if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
  uint16_t i = x + (y >> 3) * SCREEN_W;
  if (on) oledBuf[i] |= (1 << (y & 7));
  else    oledBuf[i] &= ~(1 << (y & 7));
}

void hline(int x0, int x1, int y, bool on) {
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  for (int x = x0; x <= x1; x++) px(x, y, on);
}

void disc(int cx, int cy, int r, bool on) {
  if (r < 1) { px(cx, cy, on); return; }
  for (int y = cy - r; y <= cy + r; y++) {
    int dy = y - cy;
    int dx = (int)sqrt((float)(r * r - dy * dy));
    hline(cx - dx, cx + dx, y, on);
  }
}

bool inTri(int qx, int qy, int ax, int ay, int bx, int by, int cx, int cy) {
  long d1 = (long)(qx - bx) * (ay - by) - (long)(ax - bx) * (qy - by);
  long d2 = (long)(qx - cx) * (by - cy) - (long)(bx - cx) * (qy - cy);
  long d3 = (long)(qx - ax) * (cy - ay) - (long)(cx - ax) * (qy - ay);
  return !(((d1 < 0) || (d2 < 0) || (d3 < 0)) && ((d1 > 0) || (d2 > 0) || (d3 > 0)));
}

void tri(int ax, int ay, int bx, int by, int cx, int cy, bool on) {
  int mnx = min(ax, min(bx, cx)), mxx = max(ax, max(bx, cx));
  int mny = min(ay, min(by, cy)), mxy = max(ay, max(by, cy));
  for (int y = mny; y <= mxy; y++) {
    for (int x = mnx; x <= mxx; x++) {
      if (inTri(x, y, ax, ay, bx, by, cx, cy)) px(x, y, on);
    }
  }
}

void drawHeart(int cx, int cy, int w, int h, bool on) {
  int r = w / 4;
  if (r < 2) {
    disc(cx, cy, max(1, w / 2), on);
    return;
  }
  int ty = cy - h / 2;
  int by = cy + h / 2;
  disc(cx - r, ty + r, r, on);
  disc(cx + r, ty + r, r, on);
  tri(cx - 2 * r, ty + r, cx + 2 * r, ty + r, cx, by, on);
}

void drawMouthCurve(int cx, int cy, int hw, int depth, bool smile, int th) {
  if (hw < 1) return;
  for (int dx = -hw; dx <= hw; dx++) {
    float nx = (float)dx / hw;
    int offset = (int)(depth * (1.0f - nx * nx));
    int yy = smile ? (cy + offset) : (cy - offset);
    for (int t = 0; t < th; t++) {
      px(cx + dx, smile ? (yy + t) : (yy - t), true);
    }
  }
}

// ================= DEKODER RLE + BASE64 =================
int b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

void loadRleFrame(const char* b64, uint16_t off) {
  uint16_t ci = off;
  uint32_t acc = 0;
  int bits = 0;
  uint16_t out = 0;
  bool haveCount = false;
  uint16_t runCount = 0;

  while (out < 1024) {
    char c = (char)pgm_read_byte(&b64[ci++]);
    if (c == '\0' || c == '=') break; // Pengaman akhir string
    int v = b64val(c);
    if (v < 0) continue;

    acc = (acc << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      uint8_t b = (acc >> bits) & 0xFF;
      if (!haveCount) {
        runCount = b ? b : 256;
        haveCount = true;
      } else {
        for (uint16_t k = 0; k < runCount && out < 1024; k++) {
          oledBuf[out++] = b;
        }
        haveCount = false;
      }
    }
  }
}

int getFrameIndex(unsigned long el, const uint16_t* delayArr, uint8_t count, unsigned long total) {
  if (total == 0) return 0;
  unsigned long t = el % total;
  unsigned long acc = 0;
  for (uint8_t f = 0; f < count; f++) {
    uint16_t d = pgm_read_word(&delayArr[f]);
    if (t < acc + d) return f;
    acc += d;
  }
  return count - 1;
}

// ================= RENDER EKSPRESI =================
void renderFace(unsigned long el) {
  if (gMode == M_IDLE) {
    int f = getFrameIndex(el, wink_delay, WINK_FRAME_COUNT, WINK_TOTAL_MS);
    if (f != gLastFrame) {
      gLastFrame = f;
      memset(oledBuf, 0, sizeof(oledBuf));
      loadRleFrame(wink_b64, pgm_read_word(&wink_off[f]));
      gDirty = true;
    }
    return;
  }

  if (gMode == M_HEART) {
    // Fase 1 (0-300ms): Tumbuh membesar
    // Fase 2 (>300ms): Berdenyut pelan (heartbeat)
    float scale;
    if (el < 300) {
      scale = (float)el / 300.0f;
    } else {
      float pulse = sin((el - 300) * 0.012f); // Gelombang sinus untuk efek detak
      scale = 0.92f + 0.12f * pulse;
    }

    int step = (int)(scale * 25.0f); // Resolusi animasi lebih halus (25 step)
    if (step == gLastFrame) return;
    gLastFrame = step;

    memset(oledBuf, 0, sizeof(oledBuf));
    int w = (int)(HEART_W * scale);
    int h = (int)(HEART_H * scale);
    drawHeart(EYE_LX, EYE_CY, w, h, true);
    drawHeart(EYE_RX, EYE_CY, w, h, true);
    drawMouthCurve(64, MOUTH_Y, 11, 7, true, 2);
    gDirty = true;
    return;
  }

  if (gMode == M_DEVIL) {
    // Jangan looping jika sudah mencapai frame terakhir
    int f = (el >= DEVIL_TOTAL_MS) ? (DEVIL_FRAME_COUNT - 1)
                                   : getFrameIndex(el, devil_delay, DEVIL_FRAME_COUNT, DEVIL_TOTAL_MS);
    if (f != gLastFrame) {
      gLastFrame = f;
      memset(oledBuf, 0, sizeof(oledBuf));
      loadRleFrame(devil_b64, pgm_read_word(&devil_off[f]));
      gDirty = true;
    }
    return;
  }
}

// ================= KONTROL MODE & SUARA =================
void enterMode(FaceMode m) {
  gMode = m;
  gT0 = millis();
  gLastFrame = -1;
  gDirty = true;

  switch (m) {
    case M_IDLE:
      gDur = 0;
      break;
    case M_HEART:
      gDur = 2600;
      // Nada ceria naik (Do - Mi)
      Leanbot.tone(1046, 70);
      delay(75);
      Leanbot.tone(1318, 100);
      break;
    case M_DEVIL:
      gDur = DEVIL_TOTAL_MS + 400; // Tahan ekspresi puncak 400ms sebelum kembali idle
      // Nada berat/marah turun
      Leanbot.tone(320, 90);
      delay(95);
      Leanbot.tone(210, 160);
      break;
  }
}

// ================= PEMBACAAN SENSOR SENTUH =================
bool gPrevFront = false;
unsigned long gLastEdge = 0;
unsigned long gLastTap = 0;
int gTapCount = 0;

void pollClicks() {
  bool front = (LbTouch.read(TB1A) != 0) || (LbTouch.read(TB1B) != 0);

  if (front && !gPrevFront) {
    unsigned long now = millis();
    if (now - gLastEdge > DEBOUNCE_MS) {
      gLastEdge = now;

      // Abaikan klik baru jika sedang dalam mode marah (biar animasi selesai dulu)
      if (gMode == M_DEVIL) {
        gPrevFront = front;
        return;
      }

      if (now - gLastTap > TAP_TIMEOUT_MS) {
        gTapCount = 1;
      } else {
        gTapCount++;
      }
      gLastTap = now;

      if (gTapCount >= 6) {
        gTapCount = 0;
        enterMode(M_DEVIL);
      } else if (gTapCount == 2) {
        enterMode(M_HEART);
      }
    }
  }
  gPrevFront = front;
}

// ================= MAIN PROGRAM =================
void setup() {
  Leanbot.begin();
  Wire.begin();
  Wire.setClock(400000); // Fast I2C 400kHz agar render animasi jauh lebih mulus
  oledInit();
  enterMode(M_IDLE);
}

void loop() {
  // 1. Cek input sentuh terlebih dahulu
  pollClicks();

  // 2. Hitung waktu berjalan SETELAH pollClicks agar gT0 sinkron!
  unsigned long el = millis() - gT0;

  // 3. Render dan kirim ke layar hanya jika ada perubahan frame
  renderFace(el);
  if (gDirty) {
    oledShow();
    gDirty = false;
  }

  // 4. Kembalikan ke mode Idle jika durasi ekspresi habis
  if (gMode != M_IDLE && el >= gDur) {
    gTapCount = 0; // Reset hitungan klik saat kembali normal
    enterMode(M_IDLE);
  }
}

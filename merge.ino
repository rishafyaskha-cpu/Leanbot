#include <Wire.h>
#include <avr/pgmspace.h>
#include <Leanbot.h>

// ============================================================
//  Leanbot Remote Control + Dasai Mochi 1.3" OLED (128x64)
//  Optimized Flash Footprint (< 31.000 bytes)
// ============================================================

// ---- Konfigurasi Gerak & Kecepatan Leanbot ----
int speedNormal = 1000;
int speedTurn   = 750;
char currentDir = 'S';

// ---- Konfigurasi OLED ----
#define OLED_ADDR   0x3C
#define SCREEN_W    128
#define SCREEN_H    64
#define COL_OFFSET  0

// ---- Proporsi Ekspresi Hati ----
#define EYE_LX      34
#define EYE_RX      94
#define EYE_CY      32
#define MOUTH_Y     48
#define HEART_W     28
#define HEART_H     25

// ---- Pengaturan Interaksi Sentuh ----
#define DEBOUNCE_MS     40
#define TAP_TIMEOUT_MS  1200

uint8_t oledBuf[SCREEN_W * SCREEN_H / 8];
bool gDirty = true;

// ================= DATA BITMAP (RLE + BASE64) =================
#define WINK_FRAME_COUNT 15
#define WINK_TOTAL_MS    3560
const uint16_t wink_off[15] PROGMEM   = { 0, 208, 400, 592, 768, 944, 1136, 1320, 1488, 1572, 1736, 1912, 2136, 2336, 2548 };
const uint16_t wink_delay[15] PROGMEM = { 1500, 120, 120, 120, 120, 120, 120, 120, 120, 120, 260, 260, 120, 120, 220 };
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
"AP8AXgA=LQABwALwAfgC/AL+Ef8B/gH8AfgB8AHAAYA4AAKACMACgB0AAT8e/wH8AfAyAAL+Dv8B/gH4AYAbAAEHAQ8BPxr/"
"AX8CPzIAE/8B/AHgHQABAQIDDAcFAwIBOAACDwE/BH8D/wR/Aj8BHwEPAQcBAwkAAXgB/gj/Af4BfHYACAH/AFoAKgABgALA"
"A+AE8AP4CfwB+ALwAeABwAGAYQABMAH+Hv8B/AHwAYA2AALAAuAB8Af4AfAB4AHAGQABBwEfIP8B/gHgNAAP/wH8AfABgBkA"
"AQMBBwEfAj8BfxT/A38CPwEfAQc0ABL/AfwB8AGABgABgALAA/ACeAF8BTwCHAcAAQELAwQBPgABAQEDAQcCHwE/An8D/wN/"
"Az8BHwEPAQcBAQYABQH/AGEAtQADgAzAA4BkAAHgAfAB+AT+F/8B/gH4AfABwDQAAoABwAPgAfAI+ALgAYAYAAEHAR8g/wH+"
"AeAxABP/Af4B8AGAFwABAQEHAQ8BPwF/HP8BPzEAAQEBBwEPAT8BfxH/AXwHAALgBvAC+AJ4AjgBEAYAAQEBAwIHDw8EBwED"
"AgE5AAIBAQMHBwMDAgGVAAQEAQZRAA==kQAQgDoAAoAEwA7gBMABgBUAAfAB+AL+F/8C/gH8AfAxAAH+HP8B/AH4AeAPAAEf"
"H/8B+DAAAQEBPx7/Af4PAAEDAR8Cfxz/JAACgAwAAX8c/wEfAQMTAAEBAQMBBwQPAh8LPwMfAw8BBwEDCwABBAEeAz4BfgL+"
"A/wH+AL8Av4BfgF/Az8BHwEOCwABAQIDAwcODwQHAgMBAf8ACgA=kAAGgAvAA4A3AAGABMAP4APAAYAWAAHAAfAB/AL+GP8B"
"/gH4AcAvAAH8G/8B/gH8AfABwBEAH/8B4C8AAQ8f/xEAAR8Bfx3/MQAd/wE/AQMTAAEBAQMCDwEfAj8OfwU/AR8BDwEHCwAB"
"PAF8A/wD+AzwAvgC/AH+AX4BPgEYCgABAQEHAw8DHws/BB8CDwEHAQMBAUIABQEJAwUBtgA=";

#define DEVIL_FRAME_COUNT 31
#define DEVIL_TOTAL_MS    3530
const uint16_t devil_off[31] PROGMEM   = { 0, 204, 564, 940, 1304, 1660, 2020, 2520, 3044, 3540, 4052, 4556, 5036, 5524, 6036, 6572, 7096, 4556, 5036, 5524, 6036, 6572, 7096, 7624, 8064, 8276, 8488, 8680, 8896, 9000, 9208 };
const uint16_t devil_delay[31] PROGMEM = { 100, 80, 80, 80, 80, 100, 100, 100, 100, 100, 100, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 130, 100, 90, 90, 90, 90, 100, 110, 280 };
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
"DwEDAgFKAAIDCwcCAwIBMgA=DgABwAHcD94B3AHMAcgCwAHgA8ABgEkAAUACwAJAEAABgAYAAQkBOQE9Dr0L/QP8AvgB8AHQ"
"AsABgCYAAoAFwAHgBMgBzBDuAc4NAAF4AXcBfwFwAWAHAAIDAQcBFwEfAT8JfxN7AfsCewJ4ATgVAAKAAaABsAK4BLwLvQ79"
"Ad0BPQMdAQECAAGACQABzAHuBe8B7APgAcABgAwAAgEEAw0HBAMBARsAAgMEBwEXAR8DPwh/AnsDOwMbAQsFAwEBAQACYAHw"
"AXAB+AH7AnsBeAcAAZgB3AH8Af8B/QH/A/4B/wH+Af8F/gP8A9gJwAHQB9gE3Ab8AegE4ATAAoAMAAKAA8AE4AHoBOwB6ALg"
"BPAB4AHwAeAI8AH0AfwB/gv/AQcJAAExATsDexO7Bb8JvRf9CPwD/gH8CP8X3w3eAQ4LAAEHATcBdxf3B/8Vfw97ATsCewT7"
"E7sEvwy9Aj0BHQIBEQABBgEHAR8BDwE/Af8u7wL/GPcBdw73Bf8CfwE/ARcBBwIDDgA=DQABwAreAtwCyATAAoBrAAE5AbkS"
"vQL9A/wC+AHwAdADwAGANgACgALABuAD6AP8A/4B7AHADAAC8AHyAWAFAAEBAQcBFwJ/F/8D+wL/AfsB+gJ4ATABsB8ABIAC"
"oAGwArgFvAG9BP0J/wX9Ab0BHQEBCwABwAHuA+8B7gHkAcAKAAIDAwcGDwQ3CHcCNwIXCAcBARYAARYBNhl/BHsBOwIbAwMB"
"AQEAAXACeAoAAZwE/wX+AvwB2AHQBMAEgAMADYAKwAKAHQAGgAGBDAMCAQMAAoACwAHgAvAB9AH+Bf8BZwoAAQEBEwJ7EPsD"
"uwm/BP8P/QT8A/gB8AGwAZAIwAHQAvAC+AL8BP4F/wL+HN4CDg8AAQMDBwI3DPcL/yB/AXsBfwJ7AfsBew37C7sMvwI/ATkB"
"GQMBGwABAgIHAg8BHwEPAh8JDwMHAwMBAQEAAgcCDwEvC+8O/wv3AXcBFwgHBRcENwE/ARcDBwIDAQESAA==DQABgALcBN4H"
"/gP8AcgFwAKAZwABAQI5Ar0BuwG5Eb0C/QL8AbwBuAGwAdADwAGAMAACgAbAAsgC6ALMAewH7gHIDQAB8AHyAXcBQAcAAQMC"
"BwE3En8MewF6AngBOAEwASAYAAWAAaABsAO4BLwKvQr9Ab0BHQE9AR0BDQwAAYAB7gTvAe4B4AHAAYALAAIBAQMZBwIDAQEX"
"AAEEAwcBFwM/EH8EewE7AhsBCwQDAQEBAAJgAXABeAF7AToJAAEcAfwG/wP+Ad4B3AH8AdwB2AHQI8ACgBYAAoACwAjgDMAB"
"gALAAuAD8AH0AfwB/gb/AXcLAAE7AnsBOwG7A3sD+xC7A78DvQK/BL0P/Qb8A/gD8AT4AvwD/g7/Dd8M3gFeAQ4NAAMHAXcU"
"9wv/AX8B/wJ/Af8Ufwx7DvsIuwq/A70CPQE5ARkCARYAAQIBBgMPAR8BPwb/Be8EbwMvBw8Bbw3vCv8R9wF3AScCFwI3BHcI"
"9wN3ATcBFwMHAQMQAA==DgABwAHcDt4C3ALIBsABgEkABMABQBAAAYAGAAIZATkCuRe9A/wCuAGwAdACwAGAJgACgAfAA8gD"
"zALOC+4Czg0AAfAC9wFwAWAHAAIDAQcBFwEfAT8MfwJ7AX8OewI7ATgBeAE4FQACgAKgAbAEuAG8Gr0CPQIdAgEBAAGACQAB"
"hAHuBO8B7gHsAuACwAGADAACAQMDDwcDAwEBGwACAwQHAhcCNwM/BX8BPwF/Az8EHwYDAQECAAJgAXABeAF6AnsJAAGcBv0D"
"/wH9Av4D3gL8AdgD0AvABdAE2AbcAdgByAbABIAMAAOAAsAE4ALoAuwC6BHgAuwC7gj/Ae8B/wFHCQABAwl7BvsUuwW/C70D"
"/QW9Af0L/Ar9B/8T3wneAQ4LAAEDAQcBdx73CP8BfwL/E38LexP7CbsCvwS7AfsBuwE7AzkCAREAAQIBDgIeAV4B/h3/Ae8D"
"/wjvI/8C9wb/AvcB/wL3Av8C9wF3ATcBFwMHAQMNAA==DgABwAHYDt4D3AHIBsABgEkABMABgBAAAYAGAAEJAjkGuRG9Av0D"
"/AL4AfAB0ALAAYAmAAKAB8ADyAPMD84NAAHwAfcBdwFwAUAHAAIDAQcCFwE/Dn8QewF6AjgBeBUAAoACoAGwBLgBvA29Av0G"
"vQX9Ab0BPQIdAgEBgAHACQAB6AHuBe8B7APgAcABgAwAAgEDAxAHAgMBARoAAQEBAwUHAhcGPwZ/Az8EHwYHAQMBAQFAAmAB"
"cAF4A3sBAwgAAZ0L/wL+At4C3AHYAtANwALQBtgH3AHIBsAEgAwAA4ACwATgBegS4ALsAu4B7wH/Au8B/wXvAW8JAAEDC3sE"
"+xO7Ab8NvQr9Ar0CvAn8B/0I/xDfAd4B3wzeAQ4LAAEDAQcBNxz3Av8C9wT/AX8B/xZ/EnsE+wF7AfsDOwy7Ar8EuwK5AzkB"
"GQIBEQABAgEGAx4BfgL+B/8s7yf3A3cBFwIHAQMOAA==DgAB3AzeAtwB2AHIBcACgGcAAQECOwS5Ab0CuRC9A7wC+AHwA8AB"
"gC8AAoAHwATIAswFzgPuAc4BSAwAAfAB9gF3AWABQAYAAwcBPwF3EX8MewF6A3gBcAEgGQADgAKgAbADuAS8E70C/QG9AT0C"
"HQEBCwAByAHuBO8B7gHgAcACgAsAAgMDBw4PCQcCAwEBFgABBgIHAhcBNwF3AX8Idwx/Aj8BHwEbBAMBAQEAAmABcAF6AnsJ"
"AAG9Bf0D/wT+AfwB3AHYAtAiwAKAFgACgAPAB+APwALgAvAB9AL8Af4G/wHvAQcJAAEBC3sG+xK7Ar8EvQH9Ar0F/Qa9BbwC"
"uAH4AvAE+Ab8Bf0J/xDfCt4BHg0AAwcBdx73Bf8BfwH/Fn8Pewj7AbsD+wy7A78BuwG5Ab0CPQEZAQkCARQAAgICDgMfAX8L"
"/wLvBH8BbwEvBQ8BLx/vAf8K9wEnARcCNwV3CvcCdwEXAwcBAxAADQABwAreAtwByAXAAoBrAAE5BbkQvQO8AvgBsAHQAsAB"
"gDgAAoAHwALIAegC7AHMA+4BzAHADAAC8AH2BgABAwIHAT8Qfw17AXoDeAFwAWABIB4ABIACoAGwBLgEvA69Av0BvQH9Ab0B"
"PQEBCwABwAHuA+8B7gHkAcAJAAEBAQMDBwcPAS8BJwI3AX8IdwI3AhcHBwEDFgABHAE2A3cB/xN/BnsBOwIbAwMBAQEAAXAC"
"eAoAAZgD/QL/A/4B3gLcAdgB0ATAFIAGwAHgBMABgB4ABIACgwYDAgcGAwEBAwABgALAAeAC8AH8Af4F/wEvCgABAwE7CX8G"
"/wG/DLsMvwX/A/0BvQS8A7gCsAGQCMAB0ALwAvgG/AH9Bf8E/hneAg4PAAEDAwcBNwF3G/cB/xZ/CHsDfwR7C/sBuwP7DrsD"
"vwE7Aj0BGQMBGwABAgIHAQ8GHwgPAwcDAwECAQACBwEPAS8BbxbvAf8N9wF3ATcIBwQXBjcBFwQHAQMBARIADQABwAHcC94C"
"/AHMAcgD4APAAoBnAAEBAT8BOwS/E70D/AH4AfAB0APAAYAvAAOABsACyAHoA8wFzgLuAc4BzA0AAfAB9wF3AUAHAAEDAgcB"
"Nw5/EHsBegJ4ATgBMAEgGAAEgAKgAbADuAS8Dr0F/QK9Aj0BHQENAQELAAHAAe4E7wHsAeACgAsAAQECAxkHAgMBARcAAQYD"
"BwEXAT8BNwF3Dn8CewF/A3sBOwIbAQsEAwEBAQACYAFwAnoBcAkAARwB3QL9Av8B3gH8Af4B3APeAtwB2AHQIsADgBYAAoAD"
"wAfgD8AC4APwAfQB/AH+Bv8B5woAAQMCOwd7BrsB+xK7BL8DvQX9BL0E/QP8A7wBuAL4A/AD+Ab8Af8C/Qj/Cd8C3gXfDd4B"
"Dg0AAwcBNxv3Af8B9wT/Fn8CewF/AXsCfwd7DvsQuwO/Ar0CPQE5ARkCARUAAgIBBgIPAR8BDwEvAf8C7wH/B+8FbwIvBg8B"
"LxHvAv8B9wH/FPcBdwMXAjcEdwn3AncBNwEXAgcCAxAADQABwAneA9wB2ATAA4BrAAE5Ab0BuQG7BbkBvQK5Cr0DvAK4AfAB"
"0ALAAYA4AAKABsAB4AHoAcgC6ALsAu4BzgHIDQAC8AF2BgABAwIHAT8Qfw17AXoDeAFwASAfAASAAqABsAK4BrwKvQT9Ab0C"
"/QK9AR0BAQsAAcAB7gPvAe4B5AHACgABAQEDAgcCDwEHBA8CLwI/An8BdwF/BXcDNwEXBwcBAxYAARQBPgV3EX8HewE7AhsD"
"AwEBAQABYAJ4CgABnAP9Av8B3wL+AvwB+AHQBMADgAcADIAIwAOAHgAFgAKDCwMCAQQAAYACwAHgAvAB9AH+BP8B9wFnCgAB"
"AQELATsCewH7AXsb+wT/Df0E/AP4A/AIwAHQAfAD+AH8Bf4F/xP+Bf8F3wHeAR4BDg4AAQIBBwMPAT8Bfwj/BvcQ/yJ/BHsN"
"+w67Ar8BPwE9AT8BGwMBGwABAgIHBQ8CHwgPBAcCAwIAAgcCDwFvEe8I/wv3AXcKBwMXAR8FNwEXBAcBAwEBEgA=DQABwAne"
"A9wByAXAAoBrAAE5Ab8EuQG9AbkMvQL9A/wC+AHwAdACwAGAOAADgAbAAcgB6AH4AfwC3AH+Ae4BzgHMAQgMAAHwAfYBdgYA"
"AgcBFwE3G38CewJ6AngBcAEgHwAEgAKgAbAEuAS8CL0J/QK9AR0BAQsAAYAB7gPvAe4B5AHACgABAQMHBQ8CBwInAi8GbwJn"
"AXcDNwEXBwcBAxYAARQBPgN3FH8GewE7AhsDAwEBAQABYAJ4CwAD/QP/A/4B/AH4AdAEwAOACgALgAbAA4AeAAWAAoMLAwIB"
"BAACgAHAAeAC8AH0Av4D/wHvAWcLAAEDDHsH+w+7Cb8BvQP9Ar0E/AH4ArgCsAGQAcAGgAHAAdAC8AL4A/wD/gL9A/8D/hDe"
"C98CDg8AAQMDBwE3AXca9wN/A/8cfwF7AX8Eew77ArsD+wy7Az8BGwEJAgEbAAECAgcPDwQHAQMBAgIAAQYBBwEPAS8BbxXv"
"B/8I9wF3AScIBwMXAR8FPwE3ARcEBwEDAQESAA==qQABgDMABIAFAAPAAYAFAAPAAYAaAAGAAsAB4AHwAfgB/AL+BP8B/gL8"
"Av4D/wL+AvwB/gT/AZ8BHgEEKAABIAE4AXgB/AH+B/8C/gj/Af4F/wHPAccBggKABeABwAGACAABMAF4AfgB/AH+IP8B7wHH"
"AYMpAAEcATwi/wHzAeMBwQgAARgBPAE+BH8BPwIfAT8a/wH3AeMBwSkAAQ4Bnxr/An8CPwEfAQ8BBwIDEwABBAEPAZ8S/wF/"
"AT8BHwIPAQcBAwIBBwACwAHgAvAE/AH4AXgBMAUAAYACwAHgAfAC+AH8Af4B/AF4ATgBEAUAAgcEDwIHAQMCxxD/AX8BPAE4"
"ARgZAAECAgcDDwIHAgMCBwMPAgcBAwEBEQABAQEDAgcBDwIHAwEHAAIBAQMEBwEDAgESAAEBAQMEBwEDAwECAwIHAgMBAY8A"
"kAAGgArAA4A4AAGABMAN4ATAAYAXAAHAAeAB+AH8Af4X/wL+AfgwAAH+Gv8B/gH4AfATAB//MAAf/xIAAR8Bfx3/MAAd/wE/"
"AQcUAAEDAQcBDwEfAT8Dfw7/An8CPwEfAQ8BBwoAATAB+AH8A/gE8AjgBPAD+AH8AfgBOAoAAQEBBwEPAh8SPwIfAQ8BBwED"
"QQADAQIDDAcCAwMBtQA=kQAIgAbAA4A5AAKABsAK4ATAAYAXAAHAAeAB+AH8Af4X/wH+AfwB+DAAAf4a/wH+AfgB8BMAH/8w"
"AB//EgABHwF/Hf8wAB3/AX8BHxQAAQcBDwEfAj8Cfw//An8CPwEfAQ8BBwoAATAB+AH8A/gD8ArgA/AD+AH8AfgBOAoAAQEB"
"BwEPAh8SPwEfAg8BBwEDQQADAQIDCwcDAwMBtQA=kQARgDkAAoAUwAGAFwABgAHgAvgB/hf/Af4B/AHwMAAB/hr/Af4C+BMA"
"H/8wAB//EgABHwF/Hf8wAB3/AT8BAxQAAQMBBwEPAR8CPwJ/Df8CfwM/AR8BDwEDCgABMAX4A/AK4APwBPgBeAE4CgABAQEH"
"AQ8CHxE/Ah8CDwEHAQFBAAMBAwMJBwQDAwG1AA==kQALgALABIA5AAKABsAK4ATAAYAXAAHAAeAB+AH8Af4X/wH+AfwB+DAA"
"Af4a/wH+AvgBgBIAH/8wAB//EgABHwF/Hf8wAB3/AT8BBxQAAQMBBwEPAR8CPwJ/Df8DfwI/AR8BDwEHCgABMAH4AfwD+APw"
"CuAD8AP4AfwB+AE4CgABAQEHAQ8CHxE/Ah8CDwEHAQNBAAMBAgMLBwMDAwG1AA==/wD/AIkAIsAJAAEwAfgB/AP4BPAI4ATw"
"A/gB/AH4ATgJAAFgGOAI8AFwDwADAQMDEgcEAwQBDQADAQIDDAcCAwMBEAAIAQkDCAGMAA==jgACgAPADeAEwAGANQACwAHg"
"EvAC4AHAAYAWAAHAAfAC/hn/Af4B8DAAAf4b/wH8AfgTAB7/AQMwAAE/Hv8SAAEDAT8c/zIAG/8BPwEPAQMUAAIBAQ8BHwM/"
"BH8H/wR/Az8BHwEPAQcLAAEwBfgD8AngBPAD+AH8AfgBeAsAAQMBBwEPAR8RPwIfAg8BB0EAAwECAw4HAgMDAbQAkAADgAHA"
"AYAMwAOANgACgATAD+ADwAGAFgAB4AH4AfwB/hn/Af4B+DAAAf4b/wH8AfgB4BEAIP8wAB//AXwQAAEDAR8Bfx3/MAAc/wF/"
"AT8BDxQAAQEBAwEHAw8CHw0/Ax8DDwEHAQEKAAEYATwBfgP8A/gK8AP4AvwB/gF+ATwBHAsAAQEBAwEHCw8BHwcPAwcBAwEB"
"RAAIAQIDBgG4AA==";

#define BOOT_FRAME_COUNT 12
#define BOOT_TOTAL_MS    1980
const uint16_t boot_off[12] PROGMEM   = { 0, 168, 392, 652, 1120, 1588, 2060, 2520, 3012, 3488, 3712, 3912 };
const uint16_t boot_delay[12] PROGMEM = { 140, 140, 140, 140, 150, 120, 120, 120, 140, 150, 220, 400 };
const char boot_b64[] PROGMEM =
"/wD/AIsAAYAHwATgEPAD4DAAAcAC8Aj4CvwG+ATwAeARAAEHAT8d/wHwLwABfx3/AR8BARMAAQEBAwIHAQ8CHwU/Bn8EPwQf"
"AQ8CBwEBCQABGAE8AnwC/AP4CvAE+AL8AX4BfAE8ARwKAAEBAQMCBwMPDh8CDwIHAgMMAA==3wABgBDAAoAVAAGAAsAE4ALw"
"DPgC8AHgAcABgDkAAfwB/hj/Av4B+AHgDAAB+AH+HP8B/AHgNgAe/wF+CwABPx//AeA0AAHwHf8BHw0AAQcBDwF/Hf8NAAEw"
"AXgE+ATwCeAD8AL4A/wBOAsAAQEBDwEfBD8Dfwn/A38DPwEfAQ8BBwEDEwABAQEDAwcEDwIfBQ8FBwMDAgESAAMBAgMLBwMD"
"AwG1AA==/wD/AKUAAYADwAHgBPAB4AHABAABeAH4AvwD+APwCOAD8AP4A/wBeAEQBAABwALwAfgE8ALgAsABgDoAAYABwAHg"
"AfAC+AH+Bf8BfwE/Ah8BDwEHAQMBAQYAAwEDAwwHAwMCAQkAAQMCBwEPAh8CPwF/BP8C/gH8AfgB8AHgA8ABgB8AAoACwAPg"
"AvAB+AL8Af4BfgF/Aj8BHwIPAQcDAwIBPAABAQMDAgcBDwIfAT8CfwH/Av4D/AL4AvAB4AHACAA=MAAD8AHACgABOAF4AXwK"
"AAHAAfAC+AEwVAABDAE8ATgBMAgAAQEBBwHPAucB8AHgEQABIAHwAvcCBwoAARgBHgEOAQYBAjsAAQYBDgIeAjwCeAFwAQAB"
"IAFgAuAOAAMBEgACAQ0AAcAB4AHwAuABAAIYARwCHgIPAgcrAAMYATgCMAEgCQACAQIDAQEzAAIBDAACGAEMAUQB5AH0AfAB"
"4CAACsABAAGgA/ABIBwAA4ACwAFgAXACMAIYARwCDAEEFwAB+AHwARgBAAZwBHcBYB8ACgECAAIBDgACgAPAAWACMAE4ARgC"
"DAIGAQICAwIBKQAEgAE/An8BPyIAAwYBBwMDAwABgAFAAsAB4AGgASABMAF4AfgBeAEEAQYBAgEDAwErAAFwAvgBeAIABMAB"
"gAIAAUAB8AH4Af8B/AF/AR0CASkAAQgBGgMfAQ8CBwIDPQACAQIDAgcCDwEGGAA=MAAD8AHACgACOAF8CgABwALwAfgBMFQA"
"AQwBHAE4ARAIAAEBAQcBzwHvAecC4BIAAfAC9wIHAQEJAAEYAR4BDgEGPAABBAEOAh4CPAE4AXgBcAIAAWAC4A4AAgETAAIB"
"DQABwAHgAfAC4AEAARABGAEcAh4CDwIHKwADGAE4AjABIAoAAQECAwEBMwACAQwAAhgBHAFEAeQB9ALgIAAKwAEAAaAB4AHw"
"AeABYBsAA4ABwALgAnACOAEcAgwBBgEEFwABEAL4ATgBAAZwAn8B/wF/AXQBIB4ACgEBAAQBDwACgAHAAUABYAIwARgBCAEM"
"AgYBBwIDAgEpAASAAb8CfwE/IgADBgEHAwMGAAKAAcACQAEgAbABEAEYAQwBBAEGAQIDASoAAXAC+AFwAgAEwAGAAgABQAHw"
"AfgB/wH8AX8BHQIBKwACDAEEAQcCAz8AAgECAwIHAQ8BDgEGGAA=MAAD8AHACgABMAE4AXgKAAHAAfAC+AEwVAABDAEcATgB"
"EAgAAQEBBwHPAe8B5wLgEgAB8AL3AgcBAQkAARgBHgEOAQI8AAEGAQ4CHgI8ATgBeAFwAgABYALgDgACARMAAQEOAAHABOAB"
"AAIYARwCHgEOAQ8CBysAAxgBOAEwASALAAEBAgMBATMAAgEMAAIYARwB7AHkAfQC4B8AC8ABAAGgAeAB8ALgGwACgALAAeAB"
"YAJwATACOAEYAhwCDBcAAvABEAEABXABcQR/AXYfAAoBAQAEAQgAA4ABwAFAAWABcAIwATgBGAEIAgwBBAIGAQICAwMBKgAE"
"gAG/An8BPyIAAwYBBwFDAQMBIwEgAQADEAKIAYQBhgIGAWIB+QFhAQExAAFwAXgB+AFwAgAEwAGAAgABQAHwAfgB/wH9AX8B"
"HQIBKgABGAEcAR4BHwEPAgcCAz0AAgECAwIHAg8BBhgAMAAD8AHACgABOAJ4CgABgALwAfgBMFQAAQwBPAE4ATAJAAEDAccC"
"5wHgAcASAAHwAvcCBwEBCQABGAEeAQ4BBjwAAQQBDgIeAjwBOAF4AXACAAFgAuAOAAMBEgADAQwAAsAB8ALgAQABEAEYAhwB"
"HgEOAQ8CBysAAhgCOAJwASAKAAEBAgMBASwAA4ACwAFAAWEBIwFjATEBOAMYARwBDAIEAgYBAgIbAR0BDQHtAfwB5AHgIAAK"
"wAEAAqAB8AHgASAaAAKABMADYAMwATgCGAEcAgwBBAIGBAMBAQ4AAfgB8AEQAQAGcAF3A38BYB8ACgECAAMBFwABAgMDBAEq"
"AASAAb8CfwE/IgADBgEHAwMFAASAAgABYAH4AWAyAAFwA/gBIAEAA8ACgAIAAUAB8AH5Af8B/QF/AR0CASoAARgBHAIeAQ8C"
"BwIDPQACAQIDAgcCDwEEGAA=MAAD8AHACgADeAoAAeAB8AH4AfABEFMAAQQBDAE8ATgBEAgAAQEBBwHPAe8B5wHgAcARAAEg"
"AfAC9wIHAQEJAAEYAR4BDgEGOwABBAEGAQ4CHgI8AngBcAEAAWAD4AHADAADARMAAwEMAAHAAeAB8ALgAQABGAE4ATwBPgEe"
"AR8BDwIHAQMpAAEQAhgCOAEwASAKAAQDAQEzAAEDAgEKAAEIAhgBHAHsAeQB9AHgAYAfAAvAAQABoAHgAfAB4BgAAwwCGAE4"
"AjABYAJAAcADgBsAARAB+AHwARABAAZwAXcDfwFgHwAKAQIAAgEkAAMBAgMDBgEMAggBGAMwAWAB4ALAAYASAAOAAaABPwJ/"
"AT8iAAMGAQcDAwUABIACAAHwAfgBYC8AAgEBAwFyAeQB/AFoAhgBkAHQA6ACQAHgAfAB+QH/Af0BfwEdAgEpAAEIARgBHAEe"
"AR8BDwIHAgM9AAIBAgMCBwIOAQQBAAEBFgA=MAAD8AHACgADeAoAAcAB8AH4AfBVAAEMATwBOAEQCAABAQEHAc8C5wHwAeAR"
"AAEgAfAC9wIHAQEJAAEYAR4BDgECOwABDAEGAQ4CHgI8ATgBeAFwAgABYALgDQAEARIAAwEMAALAA+ABAAIYAhwBHgIPAgcr"
"AAEQAhgBOAEwASAKAAMBAQMDAAHAAeAB+AEcAgwDBAEMARwBGAF4AXAB4AKAIAABAwEBCwABCAIYAQwBRAHkAfQB4AHAIAAK"
"wAEAAqAB8AHgCgAB/wE/DAABAwF/Af8B/AH4JgAB8AFwARABAAZwAXcCfwF3AWAfAAoBAgACAQ0AAf8NAAEBAgMsAAOAAaAB"
"PwJ/AT8iAAMGAQcDAwUABIACAAHgAfgBYAQAAQEtAAFwAvgBcAIAA8ACgAIAAUAB8AH4Af8BfAF/AR0BASoAAQgBGAEcAR4B"
"HwEPAgcCAz0AAgECAwIHAQ8BDgEEGAA=kgACgBDAAoAyAAKAA8AG4ATwBuACwAGAHQAB4AH4Af4X/wH+AfwuAAH+Gf8B/AHw"
"GAAB+AH+HP8uAB3/AoAVAAGDAccb/wEHLgABAxz/AX8BDxUAAgEBDwEfAj8Efwv/A38CPwEfAQ8BBwoAATABeAH8A/gE8Ajg"
"BPAD+AH8AfgBOAoAAQEBBwEPAh8RPwIfAQ8BBwEDAQFBAAMBAwMKBwMDAwG1AA==3wAEgArAAoAaAAGAAeAC+AH8A/4R/wP+"
"AfwB+AHwMAAB+AL+F/8B/gH8AfgB8AHAEQAB+B//AfgvAB//AfwRAAE/Hv8BAy8AHf8BfwEfFAABAwEHAQ8BHwQ/DX8FPwEf"
"AQ8BBwoAAXAF+APwCuAD8AX4AXgKAAEBAQcDDwMfDD8DHwMPAQcCAUAAAwEDAwoHAwMDAbUAkwAKgD4ABYAOwAKAGQAB4AHw"
"AvwC/hT/A/4B+AHgLwAB/AH+Gf8B/gH8AfAB4BIAIP8vAB//AfwRAAE/AX8e/y8AHv8BPwEHEwABBwEPAR8BPwJ/Ev8CfwI/"
"AQ8BBwkAAXAE+APwA+AGwAPgA/AF+AFwCQABAwEHAR8DPwR/Av8BfwT/BX8DPwIfAQcBAyAACQEWAAIBAQMGBwUPBgcDAwIB"
"tAA=";

// ================= STATE MACHINE EKSPRESI =================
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

void oledShow() {
  for (uint8_t page = 0; page < 8; page++) {
    oledCmd(0xB0 + page);
    oledCmd(0x00 | (COL_OFFSET & 0x0F));
    oledCmd(0x10 | ((COL_OFFSET >> 4) & 0x0F));
    const uint8_t* d = &oledBuf[page * SCREEN_W];
    for (uint8_t i = 0; i < SCREEN_W; i += 16) {
      Wire.beginTransmission(OLED_ADDR);
      Wire.write(0x40);
      for (uint8_t j = 0; j < 16; j++) Wire.write(d[i + j]);
      Wire.endTransmission();
    }
  }
}

void oledInit() {
  delay(100);
  static const uint8_t initSeq[] PROGMEM = {
    0xAE, 0x20, 0x00, 0xC8, 0x40, 0xA8, 0x3F, 0xD3, 0x00,
    0xD5, 0x80, 0xD9, 0xF1, 0xDA, 0x12, 0xDB, 0x40, 0xA1,
    0xA6, 0x8D, 0x14, 0x81, 0xCF, 0xA4, 0xAF
  };
  for (uint8_t i = 0; i < sizeof(initSeq); i++) {
    oledCmd(pgm_read_byte(&initSeq[i]));
  }
}

// ================= PRIMITIF GRAFIS (100% INTEGER, TANPA FLOAT/SQRT) =================
void px(int x, int y, bool on) {
  if ((unsigned)x >= SCREEN_W || (unsigned)y >= SCREEN_H) return;
  uint16_t i = x + (y >> 3) * SCREEN_W;
  uint8_t mask = 1 << (y & 7);
  if (on) oledBuf[i] |= mask;
  else    oledBuf[i] &= ~mask;
}

void hline(int x0, int x1, int y, bool on) {
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  for (int x = x0; x <= x1; x++) px(x, y, on);
}

// Midpoint Circle Algorithm (menggantikan sqrt() untuk hemat ~1.5KB Flash)
void disc(int cx, int cy, int r, bool on) {
  if (r < 1) { px(cx, cy, on); return; }
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    hline(cx - x, cx + x, cy + y, on);
    hline(cx - x, cx + x, cy - y, on);
    hline(cx - y, cx + y, cy + x, on);
    hline(cx - y, cx + y, cy - x, on);
    y++;
    if (err < 0) err += 2 * y + 1;
    else { x--; err += 2 * (y - x) + 1; }
  }
}

// Segitiga sama kaki terbalik untuk bagian bawah hati (lebih hemat Flash daripada inTri umum)
void bottomTri(int cx, int topY, int halfW, int botY, bool on) {
  int h = botY - topY;
  if (h <= 0) return;
  for (int y = topY; y <= botY; y++) {
    int dx = (halfW * (botY - y)) / h;
    hline(cx - dx, cx + dx, y, on);
  }
}

void drawHeart(int cx, int cy, int w, int h, bool on) {
  int r = w >> 2;
  if (r < 2) {
    disc(cx, cy, max(1, w >> 1), on);
    return;
  }
  int ty = cy - (h >> 1);
  int by = cy + (h >> 1);
  disc(cx - r, ty + r, r, on);
  disc(cx + r, ty + r, r, on);
  bottomTri(cx, ty + r, r << 1, by, on);
}

void drawMouthCurve(int cx, int cy, int hw, int depth, int th) {
  long hw2 = (long)hw * hw;
  for (int dx = -hw; dx <= hw; dx++) {
    int offset = (int)((depth * (hw2 - (long)dx * dx)) / hw2);
    int yy = cy + offset;
    for (int t = 0; t < th; t++) px(cx + dx, yy + t, true);
  }
}

// ================= DEKODER RLE + BASE64 =================
int8_t b64val(char c) {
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
  uint8_t bits = 0;
  uint16_t out = 0;
  bool haveCount = false;
  uint16_t runCount = 0;

  while (out < 1024) {
    char c = (char)pgm_read_byte(&b64[ci++]);
    if (c == '\0' || c == '=') break;
    int8_t v = b64val(c);
    if (v < 0) continue;

    acc = (acc << 6) | (uint8_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      uint8_t b = (acc >> bits) & 0xFF;
      if (!haveCount) {
        runCount = b ? b : 256;
        haveCount = true;
      } else {
        while (runCount-- && out < 1024) oledBuf[out++] = b;
        haveCount = false;
      }
    }
  }
}

uint8_t getFrameIndex(unsigned long el, const uint16_t* delayArr, uint8_t count, unsigned long total) {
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
// Lookup table skala denyut jantung (0..100 persen) menggantikan sin()
static const uint8_t pulseLUT[8] PROGMEM = { 92, 98, 104, 98, 92, 85, 80, 85 };

void renderFace(unsigned long el) {
  if (gMode == M_IDLE) {
    uint8_t f = getFrameIndex(el, wink_delay, WINK_FRAME_COUNT, WINK_TOTAL_MS);
    if (f != gLastFrame) {
      gLastFrame = f;
      memset(oledBuf, 0, sizeof(oledBuf));
      loadRleFrame(wink_b64, pgm_read_word(&wink_off[f]));
      gDirty = true;
    }
    return;
  }

  if (gMode == M_HEART) {
    uint8_t pct;
    if (el < 300) {
      pct = (uint8_t)((el * 100UL) / 300UL);
    } else {
      uint8_t idx = ((el - 300) / 65) & 7;
      pct = pgm_read_byte(&pulseLUT[idx]);
    }

    if (pct == gLastFrame) return;
    gLastFrame = pct;

    memset(oledBuf, 0, sizeof(oledBuf));
    int w = (HEART_W * pct) / 100;
    int h = (HEART_H * pct) / 100;
    drawHeart(EYE_LX, EYE_CY, w, h, true);
    drawHeart(EYE_RX, EYE_CY, w, h, true);
    drawMouthCurve(64, MOUTH_Y, 11, 7, 2);
    gDirty = true;
    return;
  }

  if (gMode == M_DEVIL) {
    uint8_t f = (el >= DEVIL_TOTAL_MS) ? (DEVIL_FRAME_COUNT - 1)
                                       : getFrameIndex(el, devil_delay, DEVIL_FRAME_COUNT, DEVIL_TOTAL_MS);
    if (f != gLastFrame) {
      gLastFrame = f;
      memset(oledBuf, 0, sizeof(oledBuf));
      loadRleFrame(devil_b64, pgm_read_word(&devil_off[f]));
      gDirty = true;
    }
  }
}

// ================= KONTROL MODE & SUARA =================
void enterMode(FaceMode m) {
  gMode = m;
  gT0 = millis();
  gLastFrame = -1;
  gDirty = true;

  if (m == M_IDLE) {
    gDur = 0;
  } else if (m == M_HEART) {
    gDur = 2600;
    Leanbot.tone(784, 70);  delay(80);
    Leanbot.tone(1046, 70); delay(80);
    Leanbot.tone(1319, 130);
  } else if (m == M_DEVIL) {
    gDur = DEVIL_TOTAL_MS + 400;
    Leanbot.tone(350, 100); delay(105);
    Leanbot.tone(220, 180);
  }
}

// ================= PEMBACAAN SENSOR SENTUH =================
bool gPrevFront = false;
unsigned long gLastEdge = 0;
unsigned long gLastTap = 0;
uint8_t gTapCount = 0;

void pollClicks() {
  bool front = (LbTouch.read(TB1A) != 0) || (LbTouch.read(TB1B) != 0);

  if (front && !gPrevFront) {
    unsigned long now = millis();
    if (now - gLastEdge > DEBOUNCE_MS) {
      gLastEdge = now;
      if (gMode == M_DEVIL) { gPrevFront = front; return; }

      gTapCount = (now - gLastTap > TAP_TIMEOUT_MS) ? 1 : (gTapCount + 1);
      gLastTap = now;

      if (gTapCount >= 6) {
        gTapCount = 0;
        enterMode(M_DEVIL);
      } else if (gTapCount == 2) {
        enterMode(M_HEART);
      } else {
        int f = 520 + gTapCount * 90;
        Leanbot.tone(f > 1200 ? 1200 : f, 18);
      }
    }
  }
  gPrevFront = front;
}

// ================= KONTROL GERAK & SERIAL =================
void terapkanGerak() {
  switch (currentDir) {
    case 'F': LbMotion.runLR(speedNormal, speedNormal);  LbRGB.fillColor(CRGB::Blue);   break;
    case 'B': LbMotion.runLR(-speedNormal, -speedNormal);LbRGB.fillColor(CRGB::Yellow); break;
    case 'L': LbMotion.runLR(-speedTurn, speedTurn);     LbRGB.fillColor(CRGB::Cyan);   break;
    case 'R': LbMotion.runLR(speedTurn, -speedTurn);     LbRGB.fillColor(CRGB::Cyan);   break;
    case 'S': LbMotion.runLR(0, 0);                      LbRGB.fillColor(CRGB::Green);  break;
  }
  LbRGB.show();
}

void cekSerial() {
  if (Serial.available() > 0) {
    char cmd = Serial.read();

    if (cmd == 'V') {
      int newSpeed = Serial.parseInt();
      if (newSpeed >= 200 && newSpeed <= 2000) {
        speedNormal = newSpeed;
        speedTurn   = (newSpeed * 3) / 4;
        if (currentDir != 'S') terapkanGerak();
      }
      return;
    }

    switch (cmd) {
      case 'F': case 'B': case 'L': case 'R': case 'S':
        currentDir = cmd;
        terapkanGerak();
        break;
      case 'O':
        LbGripper.close();
        LbRGB.fillColor(CRGB::Magenta);
        LbRGB.show();
        break;
      case 'C':
        LbGripper.open();
        LbRGB.fillColor(CRGB::Orange);
        LbRGB.show();
        break;
    }
  }
}

// ================= MAIN PROGRAM =================
void setup() {
  Leanbot.begin();
  LbGripper.open();
  LbRGB.fillColor(CRGB::Green);
  LbRGB.show();

  Wire.begin();
  Wire.setClock(400000);
  oledInit();

  Leanbot.tone(660, 80);  delay(90);
  Leanbot.tone(880, 80);  delay(90);
  Leanbot.tone(1320, 150);

  for (uint8_t i = 0; i < BOOT_FRAME_COUNT; i++) {
    memset(oledBuf, 0, sizeof(oledBuf));
    loadRleFrame(boot_b64, pgm_read_word(&boot_off[i]));
    oledShow();
    delay(pgm_read_word(&boot_delay[i]));
  }

  enterMode(M_IDLE);
}

void loop() {
  cekSerial();
  pollClicks();

  unsigned long el = millis() - gT0;
  renderFace(el);
  if (gDirty) {
    oledShow();
    gDirty = false;
  }

  if (gMode != M_IDLE && el >= gDur) {
    gTapCount = 0;
    enterMode(M_IDLE);
  }
}

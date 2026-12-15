#include "extras.h"
#include "display_hal.h"

typedef unsigned char U8;
typedef unsigned short U16;
#ifdef __C51__
#define ROM code
#else
#define ROM const
#endif

/* Hand drawn: Zhong, Guo, heart. Bit 15 is the leftmost pixel. */
static ROM U16 pictures[][16] = {
    {0x0180,0x0180,0x0180,0x7ffe,0x6186,0x6186,0x6186,0x6186,
     0x6186,0x7ffe,0x6186,0x0180,0x0180,0x0180,0x0180,0},
    {0,0x7ffe,0x4002,0x4002,0x5ffa,0x4182,0x4182,0x4ff2,
     0x4182,0x41a2,0x4192,0x5ffa,0x4002,0x4002,0x7ffe,0},
    {0,0,0x3c3c,0x7e7e,0xffff,0xffff,0xffff,0x7ffe,
     0x3ffc,0x1ff8,0x0ff0,0x07e0,0x03c0,0x0180,0,0},
    {0x0000,0x0000,0x0000,0x1c38,0x7ffe,0x7ffe,0x7ffe,0x3ffc,
     0x1ff8,0x0ff0,0x0fe0,0x03c0,0x0180,0x0000,0x0000,0x0000},
    {0x0000,0x0000,0x0000,0x1c70,0x1e78,0x3ffc,0x3ffc,0x1ff8,
     0x1ff0,0x07e0,0x03c0,0x0380,0x0000,0x0000,0x0000,0x0000},
    {0x0000,0x0000,0x0000,0x0000,0x0e70,0x1ff8,0x1ff8,0x0ff0,
     0x0ff0,0x07c0,0x0180,0x0180,0x0000,0x0000,0x0000,0x0000}
};

enum { STILL, SCROLL, PULSE, SLIDES, ALL_ON };
static U8 mode, picture, phase, rightward;
static U8 delay_ms = 100;
static ROM U8 sizes[] = {0,1,2,3,2,1};

static bit alarm, paused, atHour;
static U8 bell, beat, saveDelay;
static ROM U16 bellShape[] = {
    0,0x0180,0x03c0,0x07e0,0x0c30,0x1818,0x1818,0x1818,
    0x1818,0x1818,0x300c,0x6006,0x7ffe,0,0x0180,0
};

static U16 render_row(U8 row)
{
    U8 step;
    U16 current = pictures[picture][row];
    U16 next;
    if (alarm) {
        if (beat >= 5) return 0;
        if (row >= 2 && row <= 9) return 0x03c0;
        return (row == 12 || row == 13) ? 0x0180 : 0;
    }
    if (bell) {
        current = bellShape[row];
        if (row < 6) return current;
        switch ((bell >> 1) & 3) {
        case 0: return current << 1;
        case 2: return current >> 1;
        default: return current;
        }
    }
    if (mode == ALL_ON) return 0xffff;
    if (mode == PULSE) {
        return pictures[2+sizes[phase]][row];
    }
    if (mode != SCROLL || phase == 0) return current;
    step = 16-phase;
    next = pictures[(picture+1)%3][row];
    if (rightward) return (current >> phase) | (next << step);
    return (current << phase) | (next >> step);
}

static void draw(void)
{
    U8 row;
    for (row=0; row<16; ++row) HAL_Row(row,render_row(row));
    HAL_Present();
}

static void handle_key(U8 key)
{
    if (key == '6') { paused = 1; saveDelay = 20; return; }
    switch (key) {
    case '8':
        HAL_SetTestTime();
        atHour = 0;
        bell = 0;
        draw();
        return;
    case '1': case '2': case '3':
        picture = key-'1';
        mode = STILL;
        break;
    case '4': picture = 2; mode = SLIDES; break;
    case '5': picture = 2; mode = PULSE; break;
    case '7': rightward = 0; mode = SCROLL; break;
    case '9': rightward = 1; mode = SCROLL; break;
    case '+': if (delay_ms > 40) delay_ms -= 20; saveDelay = 20; return;
    case '-': if (delay_ms < 220) delay_ms += 20; saveDelay = 20; return;
    case '0': mode = ALL_ON; break;
    default: return;
    }
    paused = 0;
    saveDelay = 20;
    phase = 0;
    draw();
}

/* Save phase too, so a paused picture survives a restart. */
static void restore(void)
{
    U16 record = HAL_Load();
    picture = 2;
    if ((record & 7) > ALL_ON || ((record >> 3) & 3) > 2 ||
        (record >> 12) > 9) return;
    mode = record & 7;
    picture = (record >> 3) & 3;
    rightward = (record >> 5) & 1;
    paused = record & 64;
    phase = (record >> 8) & 15;
    if (mode == PULSE && phase >= 6) phase = 0;
    delay_ms = 40 + (record >> 12)*20;
}

static void service(void)
{
    int temp;
    bit redraw;
    redraw = alarm || bell;
    if (bell) --bell;
    if (++beat == 10) {
        beat = 0;
        temp = HAL_TempRead();
        HAL_TempStart();
        if (temp > 35*16 && temp <= 125*16) alarm = 1;
        if (temp < 33*16 && temp >= -55*16) alarm = 0;
    }
    if (beat == 0 || beat == 5) {
        if (HAL_ClockMinute() != 0) atHour = 0;
        else if (!atHour && HAL_ClockSecond() == 0) {
            atHour = 1;
            if (!alarm) bell = 50;
        }
    }
    if (saveDelay && !--saveDelay) {
        HAL_Save(((U16)((delay_ms-40)/20)<<12) | ((U16)phase<<8) |
                 (paused ? 64 : 0) | (rightward<<5) | (picture<<3) | mode);
    }
    if (redraw || alarm || bell) draw();
}

void main(void)
{
    U8 last, sample, key, previous = 0, held = 0;
    U8 slow;
    HAL_ClockInit();
    restore();
    HAL_TempStart();
    HAL_Init();
    draw();
    slow = last = sample = HAL_Ticks();
    while (1) {
        if ((U8)(HAL_Ticks()-sample) >= 10) {
            sample = HAL_Ticks();
            key = HAL_Key();
            if (key == previous && key != held) {
                held = key;
                if (key) {
                    handle_key(key);
                    last = HAL_Ticks();
                }
            }
            previous = key;
        }
        if ((U8)(HAL_Ticks()-slow) >= 100) {
            slow += 100;
            service();
        }
        if (alarm || bell || paused) continue;
        if (mode != STILL && mode != ALL_ON && (U8)(HAL_Ticks()-last) >= delay_ms) {
            last = HAL_Ticks();
            ++phase;
            if (mode == SLIDES && phase < 10) continue;
            if (mode == SLIDES || (mode == SCROLL && phase == 16)) {
                phase = 0;
                picture = (picture+1)%3;
            }
            if (mode == PULSE && phase == 6) phase = 0;
            draw();
        }
    }
}


#define F_CPU 16000000UL
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdint.h>

/* LCD CONFIG */
#define LCD_PORT PORTD
#define LCD_DDR  DDRD
#define CTRL_PORT PORTB
#define CTRL_DDR  DDRB
#define RS PB0
#define RW PB1
#define EN PB2

#define LINE1(pos) (0x80 + (pos))
#define LINE2(pos) (0xC0 + (pos))

/* Time storage (modified in ISR) */
volatile uint8_t hh = 15, mm = 15, ss = 0;

/* Tick flag set by ISR when one second has passed */
volatile uint8_t tick_flag = 0;

/* Buffer for display (main copies from volatile vars) */
char timeStr[9];

/* ---------------- LCD helper functions ---------------- */
static inline void lcd_pulse(void) {
    CTRL_PORT |= (1<<EN);
    _delay_us(1);
    CTRL_PORT &= ~(1<<EN);
}

void lcd_cmd(uint8_t cmd) {
    CTRL_PORT &= ~(1<<RS);
    CTRL_PORT &= ~(1<<RW);
    LCD_PORT = cmd;
    lcd_pulse();
    _delay_ms(2);
}

void lcd_data(uint8_t data) {
    CTRL_PORT |= (1<<RS);
    CTRL_PORT &= ~(1<<RW);
    LCD_PORT = data;
    lcd_pulse();
    _delay_ms(2);
}

void lcd_init(void) {
    LCD_DDR = 0xFF;                    /* Data pins as output */
    CTRL_DDR |= (1<<RS)|(1<<RW)|(1<<EN);/* Control pins as output */
    _delay_ms(20);
    lcd_cmd(0x38); /* 8-bit, 2 line, 5x8 */
    lcd_cmd(0x0C); /* display on, cursor off */
    lcd_cmd(0x01); /* clear */
    _delay_ms(2);
}

/* Print a RAM string (XC8 requires RAM pointer for literals in some models) */
void lcd_print(char *str, uint8_t pos) {
    lcd_cmd(pos);
    while (*str) lcd_data(*str++);
}

/* ---------------- Timer1: precise 1-second tick ----------------
   Using CTC mode with prescaler 1024:
   ticks_per_sec = F_CPU / 1024 = 16000000/1024 = 15625
   OCR1A = ticks_per_sec - 1 = 15624
*/
ISR(TIMER1_COMPA_vect) {
    /* keep ISR minimal */
    ss++;
    if (ss >= 60) {
        ss = 0;
        mm++;
        if (mm >= 60) {
            mm = 0;
            hh++;
            if (hh >= 24) hh = 0;
        }
    }
    tick_flag = 1; /* inform main loop to update display */
}

/* initialize Timer1 for 1-second interrupts */
void timer1_init(void) {
    cli();
    TCCR1B = 0;            /* clear mode & prescaler bits */
    TCCR1B |= (1<<WGM12);  /* CTC mode (clear on OCR1A) */
    OCR1A = 15624;         /* 1-second @ 16MHz with prescaler 1024 */
    TCCR1B |= (1<<CS12) | (1<<CS10); /* prescaler = 1024 */
    TIMSK1 |= (1<<OCIE1A); /* enable compare interrupt */
    sei();
}

/* ---------------- Convert time to ASCII (called in main) -------------- */
/* Copy volatile time values atomically, then format */
void build_time_string(char *buf) {
    uint8_t th, tm, ts;
    /* Atomically copy hh,mm,ss */
    cli();
    th = hh; tm = mm; ts = ss;
    sei();

    buf[0] = (th / 10) + '0';
    buf[1] = (th % 10) + '0';
    buf[2] = ':';
    buf[3] = (tm / 10) + '0';
    buf[4] = (tm % 10) + '0';
    buf[5] = ':';
    buf[6] = (ts / 10) + '0';
    buf[7] = (ts % 10) + '0';
    buf[8] = '\0';
}

/* ---------------------- MAIN ---------------------- */
int main(void) {
    /* init hardware */
    lcd_init();
    timer1_init();

    /* show static title (use RAM string to avoid XC8 flash->ram pointer issue) */
    char title[] = "REAL TIME CLOCK";
    lcd_print(title, LINE1(0));

    /* build initial display */
    build_time_string(timeStr);
    lcd_print(timeStr, LINE2(3));

    /* main loop: only update display when tick_flag is set by ISR */
    while (1) {
        if (tick_flag) {
            /* clear flag and update display */
            tick_flag = 0;
            build_time_string(timeStr);
            lcd_print(timeStr, LINE2(3));
            /* no blocking delays here that would affect responsiveness */
        }
        /* Optionally do low-priority tasks here; don't use long blocking delays */
        /* small sleep to reduce CPU banging (optional) */
        _delay_ms(5);
    }

    return 0;
}

#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "support.h"

// Base library headers ncluded for your convenience.
// ** You may have to add more depending on your practical. **
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/timer.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"
#include "hardware/uart.h"
#include "pico/rand.h"

void grader();

//////////////////////////////////////////////////////////////////////////////

// Make sure to set your pins if you are using this on your own breadboard.
// For the Platform Test Board, these are the correct pin numbers.
const int SPI_7SEG_SCK = 14;
const int SPI_7SEG_CSn = 13;
const int SPI_7SEG_TX = 15;

// NOT NEEDED since we are not using LCD/OLED in this practical.
// But it needs to be defined to avoid compiler errors.
const int SPI_DISP_SCK = -1;
const int SPI_DISP_CSn = -1;
const int SPI_DISP_TX = -1;

// Remember this from ECE 270?
// Verilog borrowed this from C.
typedef enum {
    INIT = 0,
    READY = 1,
    REACT = 2,
    RESULT = 3
} reactor_state_t;
reactor_state_t reactor_state = INIT;

// Track which button was last pressed.
int last_pressed = -1;

//////////////////////////////////////////////
// Step 1

void reaction_isr() {
    if (gpio_get_irq_event_mask(21) == GPIO_IRQ_EDGE_RISE) {
        gpio_acknowledge_irq(21, GPIO_IRQ_EDGE_RISE);
        last_pressed = 21;
        reactor_state = RESULT;
    }

    if (gpio_get_irq_event_mask(26) == GPIO_IRQ_EDGE_RISE) {
        gpio_acknowledge_irq(26, GPIO_IRQ_EDGE_RISE);
        last_pressed = 26;
        reactor_state = RESULT;
    }
}

void init_reaction_irq() {
    gpio_add_raw_irq_handler_masked(1u << 21 | 1u << 26, reaction_isr);

    gpio_init(37);
    gpio_init(38);
    gpio_init(39);

    gpio_set_dir(37, true);
    gpio_set_dir(38, true);
    gpio_set_dir(39, true);

    gpio_put(37, 1);
    gpio_put(38, 1);
    gpio_put(39, 1);
}

//////////////////////////////////////////////
//// Step 2. 

uint16_t __attribute__((aligned(16))) message[8] = {
    (0 << 8) | 0x3F,    // seven-segment value of 0
    (1 << 8) | 0x06,    // seven-segment value of 1
    (2 << 8) | 0x5B,    // seven-segment value of 2
    (3 << 8) | 0x4F,    // seven-segment value of 3
    (4 << 8) | 0x66,    // seven-segment value of 4
    (5 << 8) | 0x6D,    // seven-segment value of 5
    (6 << 8) | 0x7D,    // seven-segment value of 6
    (7 << 8) | 0x07,    // seven-segment value of 7
};
// 7-segment display font mapping
extern char font[];

void sevenseg_display(const char* str) {
    int i = 0;
    while (str[i] != '\0') {
        message[i] = font[str[i]];
    }
}

void init_sevenseg_spi() {
    gpio_set_function(13, GPIO_FUNC_SPI);
    gpio_set_function(14, GPIO_FUNC_SPI);
    gpio_set_function(15, GPIO_FUNC_SPI);

    spi_init(spi1, 125000);
    spi_set_format(spi1, 16, 0, 0, SPI_MSB_FIRST);
}

//////////////////////////////////////////////
//// Step 3. 

uint32_t last_set_time = 0;

void timer_isr() {
    reactor_state = RESULT;
    hw_set_bits(&timer_hw->intr, 1u << 0);
}

void init_reaction_timer() {

    #define ALARM_NUM 0
    #define ALARM_IRQ timer_hardware_alarm_get_irq_num(timer_hw, ALARM_NUM)

    hw_set_bits(&timer_hw->inte, 1u << 0);
    if (irq_has_handler(ALARM_IRQ) == false) {
        irq_set_exclusive_handler(ALARM_IRQ, timer_isr);
    }
    irq_set_enabled(ALARM_IRQ, true);

    uint64_t target = timer_hw->timerawl + 1000000;
    timer_hw->alarm[ALARM_NUM] = (uint32_t) target;

    last_set_time = timer_hw->alarm[ALARM_NUM];

}

//////////////////////////////////////////////
//// Step 4. 

void init_sevenseg_dma() {
    dma_channel_set_read_addr(1, &message, false);
    dma_channel_set_write_addr(1, &message, false);
    dma_channel_set_transfer_count(1, 1u << 28 | 1u << 8, false);

    uint32_t temp = 26u << 17 | 0x3 << 8 | 1u << 4 | 1u << 2 | 1u << 1;
    dma_hw->ch[0].ctrl_trig = temp;
}

//////////////////////////////////////////////////////////////////////////////

// There is no need to modify main() unless you want to add debugging output.

// The only exception may be to disable the grader() call if you think it's 
// interfering with your functionality, somehow.

int main()
{
    stdio_init_all();
    
    grader();

    init_reaction_irq();
    init_sevenseg_spi();
    init_sevenseg_dma();

    for(;;) {
        sevenseg_display("READY? ");
        sio_hw->gpio_hi_clr = (1 << (38 - 32)); // blue on
        int seed = get_rand_32() % 5;
        // between 2 and 7 seconds.
        sleep_ms(2000 + (seed * 1000));

        if (last_pressed != -1) {
            // they messed up and pressed button too early
            sevenseg_display("FAIL   !");
            sio_hw->gpio_hi_set = (1 << (38 - 32)); // blue off
            sio_hw->gpio_hi_clr = (1 << (37 - 32)); // red on
            sleep_ms(3000);
            sio_hw->gpio_hi_set = (1 << (37 - 32)); // red off
            last_pressed = -1;
            reactor_state = READY;
            continue;
        }

        // set the pushbutton wanted and then change state
        int want = (get_rand_32() % 2) ? 21 : 26;
        sio_hw->gpio_hi_set = (1 << (38 - 32)); // blue on
        reactor_state = REACT;
        if (want == 26) {
            sevenseg_display("PRESS  L");
        } else {
            sevenseg_display("PRESS  R");
        }
        init_reaction_timer();

        // wait for pushbutton or timer interrupt
        while (reactor_state != RESULT);

        // At this point, either pushbuttons or timer woke us up.
        // Find out what.
        if (reactor_state == RESULT) {
            // correct button
            if (last_pressed == want) {
                uint64_t now = timer_hw->timerawl;

                sevenseg_display("PASS");
                sio_hw->gpio_hi_clr = (1 << (39 - 32)); // green on
                sleep_ms(1000);
                
                // show diff in time
                float diff = (now - last_set_time) / 1000.00;
                char buf[9];
                snprintf(buf, sizeof(buf), "%3.3f", diff);
                sevenseg_display(buf);
                sleep_ms(2000);
            }
            else {
                sevenseg_display("FAIL");
                sio_hw->gpio_hi_clr = (1 << (37 - 32)); // red on 
            }
        }
        sleep_ms(3000);
        sio_hw->gpio_hi_set = (1 << (37 - 32)) | (1 << (39 - 32)); // red and green off
        last_pressed = -1;
        reactor_state = READY;
    }

    for(;;);
    return 0;
}
#pragma once
#include "ssd1306.h"
#include "oled_util.h"

#include <stdint.h>
#include <stdbool.h>
#include "adapter/adapter.h"

// --------------------------------------------
// BUTTON TEST SCREEN
// --------------------------------------------
#define BUTTON_WIDTH 18
#define BUTTON_HEIGHT 11
extern struct wireless_ctrl *ctrl_input;

#define OLED_TRIGGER_THRESHOLD 10

static bool oled_test_btn_pressed(uint8_t btn_id) {
    if (ctrl_input == NULL || btn_id >= 32) return false;

    switch (btn_id) {
    case PAD_LM: return ctrl_input->axes[TRIG_L].value > OLED_TRIGGER_THRESHOLD || ctrl_input->axes[TRIG_L].value < -OLED_TRIGGER_THRESHOLD;
    case PAD_RM: return ctrl_input->axes[TRIG_R].value > OLED_TRIGGER_THRESHOLD || ctrl_input->axes[TRIG_R].value < -OLED_TRIGGER_THRESHOLD;
    default: return (((uint32_t)ctrl_input->btns[0].value & (UINT32_C(1) << btn_id)) != 0);
    }
}

static void oled_test_draw_btn(ssd1306_handle_t display, int x, int y, const char *label, bool pressed) {
    oled_draw_round_rect(display, x, y, BUTTON_WIDTH, BUTTON_HEIGHT, 2, pressed);
    ssd1306_draw_text(display, x + 3, y + 2, label, !pressed);
}

void oled_draw_button_test_screen(ssd1306_handle_t display) {
    if (display == NULL) return;

    if (ctrl_input == NULL) {
        ssd1306_draw_text(display, 25, 30, "NO INPUT", true);
        return;
    }

    char debug[24];
    snprintf(debug, sizeof(debug), "BTN: %08lX", (unsigned long)ctrl_input->btns[0].value);
    ssd1306_draw_text(display, 0, 0, debug, true);

    /* D-pad */
    oled_test_draw_btn(display, 8, 17, "^", oled_test_btn_pressed(PAD_LD_UP));
    oled_test_draw_btn(display, 8, 39, "v", oled_test_btn_pressed(PAD_LD_DOWN));
    oled_test_draw_btn(display, 0, 28, "<", oled_test_btn_pressed(PAD_LD_LEFT));
    oled_test_draw_btn(display, 16, 28, ">", oled_test_btn_pressed(PAD_LD_RIGHT));

    /* Left shoulder */
    int shoulder_startx = 34;
    int left_should_starty = 17;
    oled_test_draw_btn(display, shoulder_startx, left_should_starty, "LS", oled_test_btn_pressed(PAD_LS));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + 2, left_should_starty, "LM", oled_test_btn_pressed(PAD_LM));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + BUTTON_WIDTH + 4, left_should_starty, "LJ", oled_test_btn_pressed(PAD_LJ));

    /* Right shoulder */
    int right_should_starty = left_should_starty + BUTTON_HEIGHT + 2;
    oled_test_draw_btn(display, shoulder_startx, right_should_starty, "RS", oled_test_btn_pressed(PAD_RS));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + 2, right_should_starty, "RM", oled_test_btn_pressed(PAD_RM));
    oled_test_draw_btn(display, shoulder_startx + BUTTON_WIDTH + BUTTON_WIDTH + 4, right_should_starty, "RJ", oled_test_btn_pressed(PAD_RJ));

    /* Face buttons */
    oled_test_draw_btn(display, 108, 17, "^", oled_test_btn_pressed(PAD_RB_UP));
    oled_test_draw_btn(display, 108, 39, "X", oled_test_btn_pressed(PAD_RB_DOWN));
    oled_test_draw_btn(display, 94, 28, "[]", oled_test_btn_pressed(PAD_RB_LEFT));
    oled_test_draw_btn(display, 110, 28, "O", oled_test_btn_pressed(PAD_RB_RIGHT));

    /* Center buttons */
    int center_startx = 30;
    oled_test_draw_btn(display, center_startx, 49, "SH", oled_test_btn_pressed(PAD_MS));
    oled_test_draw_btn(display, center_startx + BUTTON_WIDTH + 2, 49, "OP", oled_test_btn_pressed(PAD_MM));
    oled_test_draw_btn(display, center_startx + (BUTTON_WIDTH * 2) + 4, 49, "PS", oled_test_btn_pressed(PAD_MT));
    oled_test_draw_btn(display, center_startx + (BUTTON_WIDTH * 3) + 6, 49, "TP", oled_test_btn_pressed(PAD_MQ));
}
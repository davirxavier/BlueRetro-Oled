#include "oled_display.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "ssd1306.h"
#include "bluetooth/host.h"
#include "oled_icons.h"
#include "oled_util.h"
#include "../../managed_components/chill-sam__ssd1306/private_include/ssd1306_font.h"
#include "bluetooth/hci.h"
#include "system/manager.h"

static const ssd1306_font_t *oled_font = &ssd1306_font5x7;

#define OLED_WIDTH 128
#define OLED_HEIGHT 64
#define OLED_CURR_OPTIONS_LEN 3
#define OLED_NAV_STACK_SIZE 4
#define OLED_PLAYER_START_INDEX 2
#define OLED_LOW_BATTERY_THRESHOLD 15
#define OLED_LOW_BATTERY_INTERVAL_US (150LL * 1000000LL)

static QueueHandle_t event_queue = NULL;
static ssd1306_handle_t display;
static oled_status_t status;
static uint8_t oled_selected_index = OLED_PLAYER_START_INDEX;
static bool is_choosing = false;
static uint8_t started_choosing_value = 0;
uint8_t oled_current_slot = 0;

typedef struct {
    bool visible;
    bool yesSelected;
    bool confirmation;
    const char *title;
    void (*on_confirm)(bool result);
} oled_dialog_t;

static oled_dialog_t dialog = {0};

static uint8_t current_screen = OLED_SCREEN_HOME;
typedef struct {
    uint8_t screen;
    uint8_t selected_index;
} oled_navigation_entry_t;
static oled_navigation_entry_t navigation_stack[OLED_NAV_STACK_SIZE];
static uint8_t navigation_depth = 0;

static void oled_navigate_to(uint8_t screen)
{
    if (screen >= OLED_SCREEN_MAX) return;
    if (navigation_depth >= OLED_NAV_STACK_SIZE) return;

    navigation_stack[navigation_depth++] = (oled_navigation_entry_t) {
        .screen = current_screen,
        .selected_index = oled_selected_index
    };

    current_screen = screen;
    oled_selected_index = 0;
}

static void oled_navigate_back(void)
{
    if (navigation_depth == 0) return;

    oled_navigation_entry_t previous = navigation_stack[--navigation_depth];

    current_screen = previous.screen;
    oled_selected_index = previous.selected_index;

    if (current_screen == OLED_SCREEN_HOME)
    {
        oled_current_slot = oled_selected_index > 0 ? oled_selected_index - 1 : 0;
    }
}

static void oled_dialog_show(const char *title, const char *message, bool confirmation, void (*callback)(bool))
{
    dialog.visible = true;
    dialog.yesSelected = false;
    dialog.confirmation = confirmation;
    dialog.title = title;
    dialog.on_confirm = callback;
}

static void oled_dialog_close(void)
{
    dialog.visible = false;
    dialog.on_confirm = NULL;
}


static void oled_dialog_draw_btn(ssd1306_handle_t display, int x, int y, const char *label, bool pressed)
{
    int width = strlen(label) * (oled_font->width + 1) + 8;
    int height = oled_font->height + 4;

    oled_draw_round_rect(display, x, y, width, height, 2, pressed);
    ssd1306_draw_text(display, x + 4, y + 2, label, !pressed);
}

static void oled_dialog_draw(void)
{
    if (!dialog.visible) return;

    int w = 112;
    int h = 42;
    int x = (OLED_WIDTH - w) / 2;
    int y = (OLED_HEIGHT - h) / 2;

    // Dialog background and border
    oled_draw_round_rect(display, x, y, w, h, 4, false);
    oled_draw_round_rect(display, x + 1, y + 1, w - 2, h - 2, 3, false);

    // Title
    ssd1306_draw_text_wrapped(display, x+6, y+4, 100, oled_font->height*4, dialog.title, true);

    // Buttons
    if (dialog.confirmation)
    {
        oled_dialog_draw_btn(display, x + 17, y + 27, "YES", dialog.yesSelected);
        oled_dialog_draw_btn(display, x + 65, y + 27, "NO", !dialog.yesSelected);
    }
    else
    {
        oled_dialog_draw_btn(display, x + 41, y + 27, "OK!", true);
    }
}

static bool is_player_selected(uint8_t index)
{
    return index == oled_selected_index-OLED_PLAYER_START_INDEX;
}

static bool oled_current_player_active(void)
{
    struct bt_dev* device = NULL;
    uint8_t index = current_screen == OLED_SCREEN_HOME ? oled_selected_index-OLED_PLAYER_START_INDEX : oled_current_slot;
    return bt_host_get_active_dev_from_out_idx(index, &device) >= 0;
}

static int oled_get_next_player(void)
{
    for (uint8_t out_idx = 0; out_idx < OLED_MAX_PLAYERS; out_idx++)
    {
        struct bt_dev* device = NULL;
        if (bt_host_get_active_dev_from_out_idx(out_idx, &device) < 0)
        {
            return out_idx;
        }
    }

    return -1;
}

static void oled_get_status(oled_status_t *status)
{
    struct {
        int32_t dev_id;
        struct bt_ids *ids;
    } connected[BT_MAX_DEV];

    uint32_t connected_count = 0;

    memset(status, 0, sizeof(*status));
    status->pairing = bt_hci_get_inquiry();
    status->pairingIndex = oled_get_next_player();

    // Collect all initialized Bluetooth devices.
    for (uint32_t i = 0; i < BT_MAX_DEV; i++)
    {
        struct bt_ids *ids = bt_adapter.data[i].base.pids;
        if (ids == NULL)
        {
            continue;
        }

        if (ids->type == BT_NONE)
        {
            continue;
        }

        if (ids->type >= BT_TYPE_MAX)
        {
            continue;
        }

        if (!bt_host_is_dev_initialized(i))
        {
            continue;
        }

        connected[connected_count].dev_id = (int32_t)i;
        connected[connected_count].ids = ids;
        connected_count++;
    }

    // Sort by actual BlueRetro output/player index.
    for (uint32_t i = 0; i < connected_count; i++)
    {
        for (uint32_t j = i + 1; j < connected_count; j++)
        {
            if (connected[j].ids->out_idx < connected[i].ids->out_idx)
            {
                typeof(connected[0]) temp = connected[i];
                connected[i] = connected[j];
                connected[j] = temp;
            }
        }
    }

    // Display the first N connected devices in sorted player order.
    for (uint32_t i = 0; i < OLED_MAX_PLAYERS; i++)
    {
        oled_player_t *p = &status->players[i];

        p->connected = false;
        p->name = oled_name_unk;

        if (i >= connected_count)
        {
            continue;
        }

        int32_t dev_id = connected[i].dev_id;
        struct bt_ids *ids = connected[i].ids;

        p->bt_data_base = &bt_adapter.data[dev_id].base;
        p->connected = true;
        p->player = (uint8_t)ids->out_idx;

        if (ids->subtype > BT_SUBTYPE_DEFAULT && ids->subtype < BT_SUBTYPE_MAX)
        {
            p->name = oled_subtype_names[ids->subtype];
        }
        else
        {
            p->name = oled_type_names[ids->type];
        }
    }
}

static const oled_player_t *get_i_player(uint8_t index)
{
    for (int i = 0; i < OLED_MAX_PLAYERS; i++)
    {
        const oled_player_t *p = &status.players[i];
        if (p->player == index)
        {
            return p;
        }
    }
    return NULL;
}

static uint8_t oled_get_text_x_right_len(ssd1306_handle_t display, size_t len)
{
    return OLED_WIDTH - len * (oled_font->width + 1) - 4;
}


static uint8_t oled_get_text_x_right(ssd1306_handle_t display, const char *text)
{
    return oled_get_text_x_right_len(display, text == NULL ? 0 : strlen(text));
}

static void oled_draw_p_home(uint8_t index, int lineStartY, bool compact)
{
    const oled_player_t *p = get_i_player(index);
    char buf[32];
    int startLineX = 4;
    if (is_player_selected(index))
        oled_draw_round_rect(display, 1, lineStartY - 4, OLED_WIDTH - 2,
                             compact ? (oled_font->height * 2 + 10) : oled_font->height + 8,
                             3, false);

    // Player label
    snprintf(buf, sizeof(buf), "%s%d", OLED_PLAYER_PREFIX, index + 1);
    int labelWidth = strlen(buf) * (oled_font->width + 1) + 1;
    int labelHeight = oled_font->height + 2;

    oled_draw_round_rect(display, startLineX, lineStartY - 1, labelWidth, labelHeight, 2, true);
    ssd1306_draw_text(display, startLineX + 1, lineStartY, buf, false);

    // Controller name
    snprintf(buf, sizeof(buf), "%s", p != NULL && p->name != NULL && p->connected ? p->name : "--");

    if (compact)
    {
        ssd1306_draw_text(display, startLineX, lineStartY + oled_font->height + 3, buf, true);
    }
    else
    {
        ssd1306_draw_text(display, startLineX + labelWidth + 4, lineStartY, buf, true);
    }

    // Battery or connection status
    if (p != NULL && p->connected && p->bt_data_base != NULL && p->bt_data_base->battery_valid)
        snprintf(buf, sizeof(buf), "%u%%", (unsigned int)p->bt_data_base->battery_percent);
    else if (index == status.pairingIndex)
        strcpy(buf, OLED_NEXT);
    else if (p != NULL && p->connected)
        strcpy(buf, OLED_ON_STR);
    else
        strcpy(buf, "--");

    if (compact)
        ssd1306_draw_text(display, oled_get_text_x_right(display, buf), lineStartY + oled_font->height + 3, buf, true);
    else
        ssd1306_draw_text(display, oled_get_text_x_right(display, buf), lineStartY, buf, true);

    if (compact && p != NULL && p->bt_data_base != NULL && p->bt_data_base->battery_valid && index < OLED_MAX_PLAYERS)
    {
        static int64_t timers[OLED_MAX_PLAYERS] = {};
        static uint8_t indexes[OLED_MAX_PLAYERS] = {};
        static bool battery_visible[OLED_MAX_PLAYERS] = {true};

        static const uint8_t *icons[] = {
            oled_icon_battery_0_16,
            oled_icon_battery_25_16,
            oled_icon_battery_50_16,
            oled_icon_battery_75_16,
            oled_icon_battery_100_16
        };

        uint8_t battery = p->bt_data_base->battery_percent;
        bool charging = p->bt_data_base->battery_charging;
        bool full = p->bt_data_base->battery_full;

        int64_t now = esp_timer_get_time();
        const uint8_t *icon = NULL;

        if (charging && !full)
        {
            if (now - timers[index] >= 400000)
            {
                indexes[index] = (indexes[index] + 1) % 5;
                timers[index] = now;
            }

            icon = icons[indexes[index]];
            battery_visible[index] = true;
        }
        else if (battery <= 25 && !full)
        {
            if (now - timers[index] >= 400000)
            {
                battery_visible[index] = !battery_visible[index];
                timers[index] = now;
            }

            icon = battery_visible[index] ? (battery > 10 ? oled_icon_battery_25_16 : oled_icon_battery_0_16) : NULL;
        }
        else
        {
            indexes[index] = 0;
            battery_visible[index] = true;

            if (full || battery > 75)
                icon = oled_icon_battery_100_16;
            else if (battery > 50)
                icon = oled_icon_battery_75_16;
            else if (battery > 25)
                icon = oled_icon_battery_50_16;
            else
                icon = oled_icon_battery_25_16;
        }

        if (icon != NULL)
        {
            oled_draw_icon_wide(display, OLED_WIDTH - 20, lineStartY - 1, icon, true, 1);
        }
    }
}

static void oled_draw_players_home(int lineStartY)
{
    const uint8_t count = OLED_MAX_PLAYERS;

    if (count <= 2)
    {
        int rowHeight = OLED_HEIGHT / count - 8;

        for (uint8_t i = 0; i < count; i++)
        {
            int y = i * rowHeight + lineStartY;
            oled_draw_p_home(i, y, true);
        }
    }
    else
    {
        for (uint8_t i = 0; i < count; i++)
        {
            int y = lineStartY + ((oled_font->height + 5) * i);
            oled_draw_p_home(i, y, false);
        }
    }
}

static bool should_list_option(oled_screen_option_t *option)
{
    return option != NULL && option->screen == current_screen && (option->should_appear == NULL || option->should_appear());
}

static size_t get_options_count()
{
    size_t options_count = 0;

    for (size_t i = 0; i < oled_screen_options_count; i++)
    {
        if (should_list_option(&oled_screen_options[i]))
        {
            options_count++;
        }
    }

    return options_count;
}

static oled_screen_option_t *get_selected_option()
{
    oled_screen_option_t *selected_option = NULL;
    size_t matching_index = 0;

    for (size_t i = 0; i < oled_screen_options_count; i++)
    {
        if (!should_list_option(&oled_screen_options[i]))
        {
            continue;
        }

        if (matching_index == oled_selected_index)
        {
            selected_option = &oled_screen_options[i];
            break;
        }

        matching_index++;
    }

    return selected_option;
}

static void oled_draw_scroll_screen(uint8_t lineStartY)
{
    size_t options_count = get_options_count();
    if (oled_selected_index >= options_count)
    {
        oled_selected_index = options_count - 1;
    }

    size_t first_visible = oled_selected_index >= OLED_CURR_OPTIONS_LEN ? oled_selected_index - OLED_CURR_OPTIONS_LEN + 1 : 0;
    const oled_screen_option_t *visible_options[OLED_CURR_OPTIONS_LEN] = {0};
    size_t matching_index = 0;
    for (size_t i = 0; i < oled_screen_options_count; i++)
    {
        if (!should_list_option(&oled_screen_options[i]))
            continue;

        if (matching_index >= first_visible && matching_index < first_visible + OLED_CURR_OPTIONS_LEN)
        {
            visible_options[matching_index - first_visible] = &oled_screen_options[i];
        }

        matching_index++;
    }

    int startLineX = 5;
    for (uint8_t i = 0; i < OLED_CURR_OPTIONS_LEN; i++)
    {
        const oled_screen_option_t *option = visible_options[i];
        if (option == NULL || option->name == NULL) continue;

        int startY = lineStartY + ((oled_font->height + 6) * i) + 4;
        bool selected = (first_visible + i) == oled_selected_index;

        if (selected && !is_choosing)
        {
            oled_draw_round_rect(display, 1, startY - 3, OLED_WIDTH - 8, oled_font->height + 6, 3, false);
        }

        ssd1306_draw_text(display, startLineX, startY, option->name, true);

        int valueX = 0;
        int valueWidth = 0;
        char valueBuf[10] = {0};

        uint8_t optionValue = option->def;
        if (option->getter != NULL)
        {
            optionValue = option->getter();
        }

        switch (option->type)
        {
        case OLED_OPTION_TYPE_NUM:
                snprintf(valueBuf, sizeof(valueBuf), "%d%s", optionValue, option->suffix);
                break;

            case OLED_OPTION_TYPE_OPT:
                if (optionValue < option->option_list_len)
                {
                    snprintf(valueBuf, sizeof(valueBuf), "%s", option->option_list[optionValue]);
                }
                break;

            default:
                snprintf(valueBuf, sizeof(valueBuf), ">");
                break;
        }

        valueWidth = strlen(valueBuf) * (oled_font->width + 1);
        valueX = OLED_WIDTH - valueWidth - 10;

        if (is_choosing && selected)
        {
            oled_draw_round_rect(display, valueX - 3, startY - 3, valueWidth + 6, oled_font->height + 6, 2, true);
            ssd1306_draw_text(display, valueX, startY, valueBuf, false);
        }
        else
        {
            ssd1306_draw_text(display, valueX, startY, valueBuf, true);
        }
    }

    int scrollbarX = OLED_WIDTH - 3;
    int scrollbarY = lineStartY + 1;
    int scrollbarHeight = (oled_font->height + 6) * OLED_CURR_OPTIONS_LEN;

    ssd1306_draw_line(display, scrollbarX, scrollbarY, scrollbarX, scrollbarY + scrollbarHeight, true);

    int thumbHeight = options_count > OLED_CURR_OPTIONS_LEN ? scrollbarHeight * OLED_CURR_OPTIONS_LEN / options_count : scrollbarHeight;
    if (thumbHeight < 4) thumbHeight = 4;

    int maxScroll = options_count > OLED_CURR_OPTIONS_LEN ? options_count - OLED_CURR_OPTIONS_LEN : 0;
    int scrollIndex = first_visible;
    int thumbY = scrollbarY;

    if (maxScroll > 0)
    {
        thumbY += (scrollbarHeight - thumbHeight) * scrollIndex / maxScroll;
    }

    oled_draw_round_rect(display, scrollbarX - 1, thumbY, 3, thumbHeight, 1, true);
}

static void oled_draw_header(int horizontalPadding, int headerStartY)
{
    ssd1306_draw_text(display, horizontalPadding, headerStartY, oled_screen_names[current_screen], true);
    int lineY = headerStartY + oled_font->height + 2;
    ssd1306_draw_line(display, 0, lineY, OLED_WIDTH-1, lineY, true);

    if (!oled_screen_confs[current_screen].no_player)
    {
        char name[32];
        snprintf(name, sizeof(name), "%s%d", OLED_PLAYER_PREFIX, oled_current_slot+1);
        ssd1306_draw_text(display, oled_get_text_x_right(display, name), headerStartY, name, true);
    }
}

static void oled_draw_content()
{
    ssd1306_clear(display);

    if (dialog.visible)
    {
        oled_dialog_draw();
        ESP_ERROR_CHECK(ssd1306_display(display));
        return;
    }

    const int horizontalPadding = 4;
    const int verticalPadding = 2;
    const int headerStartY = 2;
    int pStartY = headerStartY + oled_font->height + (verticalPadding*3);

    const oled_screen_conf_t *conf = &oled_screen_confs[current_screen];
    if (current_screen == OLED_SCREEN_HOME)
    {
        ssd1306_draw_text(display, horizontalPadding, headerStartY, "BLUE_RETR0", true);

        int iconX = OLED_WIDTH-OLED_ICON_WIDTH-2;
        oled_draw_icon(display, iconX, headerStartY, oled_icon_settings_8, true, 1);
        oled_draw_icon(display, iconX-OLED_ICON_WIDTH-8, headerStartY, oled_icon_bt_8, true, 1);

        if (oled_selected_index == 0)
        {
            oled_draw_round_rect(display, iconX-OLED_ICON_WIDTH-10, headerStartY-2, OLED_ICON_WIDTH+4, OLED_ICON_HEIGHT+4, 3, false);
        }
        else if (oled_selected_index == 1)
        {
            oled_draw_round_rect(display, iconX-2, headerStartY-2, OLED_ICON_WIDTH+4, OLED_ICON_HEIGHT+4, 3, false);
        }

        oled_draw_players_home(pStartY+2);
    }
    else if (conf != NULL && conf->draw_fn != NULL)
    {
        oled_draw_header(horizontalPadding, headerStartY);
        conf->draw_fn(display);
    }
    else if (current_screen >= OLED_SCREEN_SETTINGS)
    {
        oled_draw_header(horizontalPadding, headerStartY);
        oled_draw_scroll_screen(pStartY);
    }

    ESP_ERROR_CHECK(ssd1306_display(display));
}

static void oled_check_low_battery(void)
{
    static int64_t last_alert_time = 0;

    int64_t now = esp_timer_get_time();

    for (uint8_t i = 0; i < OLED_MAX_PLAYERS; i++)
    {
        const oled_player_t *p = &status.players[i];

        if (!p->connected || p->bt_data_base == NULL)
            continue;

        if (!p->bt_data_base->battery_valid)
            continue;

        uint8_t battery = p->bt_data_base->battery_percent;
        bool charging = p->bt_data_base->battery_charging;

        if (battery <= OLED_LOW_BATTERY_THRESHOLD && !charging)
        {
            if (last_alert_time == 0 ||
                now - last_alert_time >= OLED_LOW_BATTERY_INTERVAL_US)
            {
                buzzer_play(BUZZER_SONG_BATTERY_LOW);
                last_alert_time = now;
            }

            return;
        }
    }
}

static void oled_update()
{
    oled_get_status(&status);
    oled_draw_content();
    oled_check_low_battery();

    bool inquiry = bt_hci_get_inquiry();
    if (current_screen == OLED_SCREEN_PAIR && !inquiry)
    {
        sys_mgr_cmd(SYS_MGR_CMD_INQ_START);
    }
    else if (current_screen != OLED_SCREEN_PAIR && inquiry)
    {
        sys_mgr_cmd(SYS_MGR_CMD_INQ_STOP);
    }
}

static void oled_cmd_process(oled_cmd_t cmd);

void oled_config_save(void)
{
    config_update(config_get_src());
}

static void oled_cmd_critical(oled_cmd_t cmd)
{
    if (event_queue == NULL) return;

    if (xQueueSendToFront(event_queue, &cmd, portMAX_DELAY) != pdTRUE)
    {
        ESP_LOGW("OLED", "Event queue full");
    }
}

static void oled_task(void *arg)
{
    oled_cmd_t cmd;
    while (1)
    {
        const oled_screen_conf_t *conf = &oled_screen_confs[current_screen];

        if (xQueueReceive(event_queue, &cmd, pdMS_TO_TICKS(conf->fast_update ? 25 : 1000)) == pdTRUE)
        {
            oled_cmd_process(cmd);
        }

        oled_update();
    }
}

static void oled_update_task(void *arg)
{
    while (1)
    {
        if (current_screen != OLED_SCREEN_HOME && !oled_screen_confs[current_screen].no_player && !oled_current_player_active())
        {
            oled_cmd_critical(OLED_RETURN_HOME);
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

esp_err_t oled_init_tasks()
{
    // Initialize I2C
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_17,
        .scl_io_num = GPIO_NUM_16,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    i2c_master_bus_handle_t bus_handle;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus_handle));

    // Configure OLED
    ssd1306_config_t cfg = {
        .bus = SSD1306_I2C,
        .width = OLED_WIDTH,
        .height = OLED_HEIGHT,
        .iface.i2c = {
            .port = I2C_NUM_0,
            .addr = 0x3C,
            .rst_gpio = GPIO_NUM_NC,
        },
    };

    ESP_ERROR_CHECK(ssd1306_new_i2c(&cfg, &display));
    event_queue = xQueueCreate(10, sizeof(oled_cmd_t));
    if (event_queue == NULL) {
        ESP_LOGE("OLED", "Event queue creation failed");
        return ESP_ERR_NO_MEM;
    }

    if (xTaskCreatePinnedToCore(oled_task, "oled_task", 4096, NULL, 1, NULL, 0) != pdPASS) {
        ESP_LOGE("OLED", "Failed to create oled_task");
        return ESP_ERR_NO_MEM;
    }

    if (xTaskCreatePinnedToCore(oled_update_task, "oled_update_task", 1024, NULL, 5, NULL, 0) != pdPASS) {
        ESP_LOGE("OLED", "Failed to create oled_update_task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

void oled_update_vals()
{
 // TODO load
}

static bool oled_dialog_cmd(oled_cmd_t cmd)
{
    if (!dialog.visible) return false;

    switch (cmd)
    {
        case OLED_UP:
        case OLED_DOWN:
            dialog.yesSelected = !dialog.yesSelected;
            buzzer_play(BUZZER_SONG_CHANGE);
            break;

        case OLED_CONFIRM:
        {
            void (*callback)(bool) = dialog.on_confirm;

            oled_dialog_close();

            if (dialog.confirmation)
            {
                if (callback != NULL)
                    callback(dialog.yesSelected);

                buzzer_play(dialog.yesSelected ? BUZZER_SONG_CHANGE : BUZZER_SONG_DISCONNECTED);
                break;
            }

            buzzer_play(BUZZER_SONG_CHANGE);
            break;
        }

        case OLED_BACK:
            oled_dialog_close();
            buzzer_play(BUZZER_SONG_DISCONNECTED);
            break;

        default:
            break;
    }

    return true;
}

static void do_disconnect(bool acc)
{
    if (!acc)
    {
        return;
    }

    struct bt_dev *device = NULL;
    int dev_id = bt_host_get_active_dev_from_out_idx(oled_current_slot, &device);
    if (dev_id < 0 || device == NULL)
    {
        oled_dialog_show("Controller not found!", NULL, false, NULL);
        return;
    }

    bt_hci_disconnect(device);
    oled_cmd_critical(OLED_RETURN_HOME);
}

static void do_disconnect_all(bool acc)
{
    if (!acc)
    {
        return;
    }

    bt_host_disconnect_all();
    oled_cmd_critical(OLED_RETURN_HOME);
}

static void do_factory_reset(bool acc)
{
    if (!acc)
    {
        return;
    }

    ssd1306_clear(display);
    sys_mgr_cmd(SYS_MGR_CMD_FACTORY_RST);
}

static void confirm_choosing()
{
    is_choosing = false;
    oled_config_save();
    started_choosing_value = 0;
}

static void do_confirm_option(bool acc)
{
    if (!acc)
    {
        return;
    }

    confirm_choosing();
    oled_dialog_show("Success!", "Wait a few seconds for refresh.", false, NULL);
}

static void handle_option(const oled_screen_option_t *option)
{
    if (option == NULL)
    {
        return;
    }

    if (is_choosing && option->on_confirm_event == OLED_OPTION_EVENT_CONFIRM)
    {
        oled_dialog_show("Confirm Action", "", true, do_confirm_option);
    }
    else if (is_choosing)
    {
        confirm_choosing();
    }
    else if (option->type == OLED_OPTION_TYPE_NUM || option->type == OLED_OPTION_TYPE_OPT)
    {
        is_choosing = true;
        started_choosing_value = option->getter != NULL ? option->getter() : option->def;
        return;
    }

    // TODO

    switch (option->on_confirm_event)
    {
        case OLED_OPTION_EVENT_DISCONNECT_ALL:
        {
            oled_dialog_show("Confirm disconnect all?", NULL, true, do_disconnect_all);
            break;
        }
        case OLED_OPTION_EVENT_FACTORY_RESET:
            {
                oled_dialog_show("Confirm factory reset?", NULL, true, do_factory_reset);
                break;
            }
        case OLED_OPTION_EVENT_DISCONNECT:
        {
            do_disconnect(true);
            break;
        }
        default: ;
    }
}

static void handle_choosing_move(bool up)
{
    oled_screen_option_t *option = get_selected_option();
    if (option == NULL || option->type == OLED_OPTION_NONE ||  option->setter == NULL)
    {
        return;
    }

    int val = option->getter != NULL ? option->getter() : option->def;
    val += up ? option->step : -option->step;

    int min;
    int max;
    if (option->type == OLED_OPTION_TYPE_NUM)
    {
        min = option->min;
        max = option->max;
    }
    else if (OLED_OPTION_TYPE_OPT)
    {
        min = 0;
        max = option->option_list_len-1;
    }

    if (val < min)
    {
        val = min;
    }
    else if (val > max)
    {
        val = max;
    }

    option->setter(val);
}

static void oled_cmd_process(oled_cmd_t cmd)
{
    if (cmd == OLED_REFRESH || oled_dialog_cmd(cmd))
    {
        return;
    }

    bool isHome = current_screen == OLED_SCREEN_HOME;
    switch (cmd)
    {
        case OLED_UP:
        {
            if (is_choosing)
            {
                handle_choosing_move(true);
                buzzer_play(BUZZER_SONG_CHANGE);
                break;
            }

            if (oled_selected_index > 0)
            {
                oled_selected_index--;
                buzzer_play(BUZZER_SONG_CHANGE);
            }
            else
            {
                buzzer_play(BUZZER_SONG_DISCONNECTED);
            }
            break;
        }
        case OLED_DOWN:
        {
            if (is_choosing)
            {
                handle_choosing_move(false);
                buzzer_play(BUZZER_SONG_CHANGE);
                break;
            }

            size_t options_count = isHome ? OLED_MAX_PLAYERS+OLED_PLAYER_START_INDEX : get_options_count();
            if (options_count > 0 && oled_selected_index < options_count - 1)
            {
                oled_selected_index++;
                buzzer_play(BUZZER_SONG_CHANGE);
            }
            else
            {
                buzzer_play(BUZZER_SONG_DISCONNECTED);
            }
            break;
        }
        case OLED_CONFIRM:
        {
            const oled_screen_option_t *option = get_selected_option();
            if (!isHome && option == NULL)
            {
                break;
            }

            if (isHome || option->type == OLED_OPTION_TYPE_NAV)
            {
                int new_screen = -1;

                if (current_screen == OLED_SCREEN_HOME && oled_selected_index == 0)
                {
                    oled_current_slot = 0;
                    new_screen = OLED_SCREEN_PAIR;
                }
                else if (current_screen == OLED_SCREEN_HOME && oled_selected_index == 1)
                {
                    oled_current_slot = 0;
                    new_screen = OLED_SCREEN_MANAGEMENT;
                }
                else if (current_screen == OLED_SCREEN_HOME)
                {
                    bool has_player = oled_current_player_active();
                    oled_current_slot = has_player ? oled_selected_index-OLED_PLAYER_START_INDEX : oled_current_slot;
                    new_screen = has_player ? OLED_SCREEN_SETTINGS : -1;
                }
                else
                {
                    new_screen = option->navigation_screen;
                }

                if (new_screen < 0 || new_screen >= OLED_SCREEN_MAX)
                {
                    buzzer_play(BUZZER_SONG_DISCONNECTED);
                    break;
                }

                oled_navigate_to(new_screen);
                buzzer_play(BUZZER_SONG_CHANGE);
            }
            else
            {
                handle_option(option);
                buzzer_play(BUZZER_SONG_CHANGE);
            }
            break;
        }
        case OLED_BACK:
        {
            if (is_choosing)
            {
                const oled_screen_option_t *option = get_selected_option();
                if (option->setter != NULL)
                {
                    option->setter(started_choosing_value);
                }
                buzzer_play(BUZZER_SONG_ERROR);
                is_choosing = false;
                break;
            }

            if (navigation_depth == 0)
            {
                buzzer_play(BUZZER_SONG_DISCONNECTED);
            }
            else
            {
                buzzer_play(BUZZER_SONG_CHANGE);
            }

            oled_navigate_back();
            break;
        }
        case OLED_RETURN_HOME:
        {
            oled_current_slot = 0;
            oled_selected_index = OLED_PLAYER_START_INDEX;
            current_screen = 0;
            navigation_depth = 0;
            break;
        }
        default: ;
    }
}

void oled_cmd(oled_cmd_t cmd)
{
    if (event_queue == NULL) return;

    if (xQueueSend(event_queue, &cmd, 0) != pdTRUE)
    {
        ESP_LOGW("OLED", "Event queue full");
    }
}

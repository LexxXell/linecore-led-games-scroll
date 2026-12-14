#include "../../games/console.hpp"
#include "linecore/runtime.hpp"
#include "pads.h"
#include "speaker.h"

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "nvs_flash.h"

#include <atomic>
#include <cinttypes>
#include <new>

namespace {
constexpr char Tag[] = "linecore";
constexpr unsigned QueueDepth = 32;
struct Frame { std::array<lc::Color, lc::MaxPixels> pixels{}; };
lc::Console console;
[[maybe_unused]] Frame* producerFrame;
StaticQueue_t padStorage;
uint8_t padBytes[QueueDepth * sizeof(pad_report_t)];
QueueHandle_t pads;
[[maybe_unused]] QueueHandle_t frames;
std::atomic<uint32_t> overflow{0}, ledMaxUs{0}, ledErrors{0};
TaskHandle_t ledTaskHandle = nullptr, bluetoothTaskHandle = nullptr;
nvs_handle_t settings{};
bool hasSettings = false;

#ifdef CONFIG_LINECORE_LED
struct StripLimits {
    int gpio, pixels, idleMa, budgetMa, channelMa;
};
StripLimits stripLimits{CONFIG_LINECORE_GPIO, CONFIG_LINECORE_PIXELS, CONFIG_LINECORE_IDLE_MA,
                       CONFIG_LINECORE_BUDGET_MA, CONFIG_LINECORE_CHANNEL_MA};
#else
void* stripLimits = nullptr;
#endif

void ledTask([[maybe_unused]] void* configuration) {
#if defined(CONFIG_LINECORE_LED) && !defined(CONFIG_LINECORE_MODEL_UNKNOWN) && !defined(CONFIG_LINECORE_ORDER_UNKNOWN)
    const auto& limits = *static_cast<const StripLimits*>(configuration);
    const int pin = limits.gpio;
    const int count = limits.pixels;
    if (frames && pin >= 0 && (pin < 6 || pin > 11) && GPIO_IS_VALID_OUTPUT_GPIO(pin) && count > 0 &&
        limits.budgetMa > count * limits.idleMa && limits.channelMa > 0) {
        led_strip_config_t stripConfig{};
        stripConfig.strip_gpio_num = pin;
        stripConfig.max_leds = count;
#if CONFIG_LINECORE_MODEL_WS2812
        stripConfig.led_model = LED_MODEL_WS2812;
#else
        stripConfig.led_model = LED_MODEL_SK6812;
#endif
        auto& format = stripConfig.color_component_format.format;
        format.r_pos = 0;
        format.g_pos = 1;
#if CONFIG_LINECORE_ORDER_GRB
        format.r_pos = 1;
        format.g_pos = 0;
#endif
        format.b_pos = 2;
        format.w_pos = 3;
        format.bytes_per_color = 1;
        format.num_components = 3;

        led_strip_handle_t strip = nullptr;
#ifdef CONFIG_LINECORE_SPI
        led_strip_spi_config_t bus{};
        bus.clk_src = SPI_CLK_SRC_DEFAULT;
        bus.spi_bus = SPI2_HOST;
        bus.flags.with_dma = true;
        auto status = led_strip_new_spi_device(&stripConfig, &bus, &strip);
#else
        led_strip_rmt_config_t bus{};
        bus.clk_src = RMT_CLK_SRC_DEFAULT;
        bus.resolution_hz = 10000000;
        bus.mem_block_symbols = 128;
        auto status = led_strip_new_rmt_device(&stripConfig, &bus, &strip);
#endif
        if (status == ESP_OK) status = led_strip_clear(strip);
        Frame* consumerFrame = nullptr;
        if (status == ESP_OK) {
            consumerFrame = new (std::nothrow) Frame;
            if (!consumerFrame) status = ESP_ERR_NO_MEM;
        }
        if (status == ESP_OK) {
            for (;;) {
                xQueueReceive(frames, consumerFrame, portMAX_DELAY);
                auto start = esp_timer_get_time();
                for (int i = 0; i < count; ++i) {
                    const auto pixel = consumerFrame->pixels[i];
                    status = led_strip_set_pixel(strip, i, pixel.r, pixel.g, pixel.b);
                    if (status != ESP_OK) break;
                }
                if (status == ESP_OK) status = led_strip_refresh(strip);
                if (status != ESP_OK) {
                    ++ledErrors;
                    const auto cleared = led_strip_clear(strip);
                    ESP_LOGE(Tag, "LED driver fault %s, clear %s. Output halted.",
                             esp_err_to_name(status), esp_err_to_name(cleared));
                    break;
                }
                const auto elapsed = static_cast<uint32_t>(esp_timer_get_time() - start);
                ledMaxUs.store(std::max(elapsed, ledMaxUs.load()));
            }
        } else {
            ESP_LOGE(Tag, "LED initialization failed with %s", esp_err_to_name(status));
        }
        delete consumerFrame;
        if (strip) led_strip_del(strip);
    } else {
        ESP_LOGW(Tag, "LED output disabled by incomplete configuration");
    }
#else
    ESP_LOGI(Tag, "LED output disabled");
#endif
    // Keep the task handle valid for stack watermark sampling.
    vTaskSuspend(nullptr);
}

void gameTask(void*) {
    lc::FixedClock clock;
    uint64_t previousFrame = 0, previousLog = 0;
    uint8_t savedBrightness = console.brightness();
    uint64_t brightnessChanged = 0;
    uint32_t tickMax = 0, renderMax = 0, inputMax = 0;
    bool lastBlackout = false;
    for (;;) {
        const auto now = static_cast<uint64_t>(esp_timer_get_time());
        clock.advance(now, [&] {
            auto start = esp_timer_get_time();
            pad_report_t report{};
            for (unsigned i = 0; i < QueueDepth && xQueuePeek(pads, &report, 0); ++i) {
                if (report.timestamp_us > clock.tickEndUs()) break;
                if (!xQueueReceive(pads, &report, 0)) break;
                const auto received = static_cast<uint64_t>(esp_timer_get_time());
                inputMax = std::max(inputMax, static_cast<uint32_t>(received - report.timestamp_us));
                console.input(report.player, {report.timestamp_us, report.buttons,
                    report.x, report.y, report.rx, report.ry, report.lt, report.rt});
            }
            console.step(clock.tickEndUs());
            linecore_pcm_music(console.music());
            lc::audio::Effect ignored{};
            while (console.effect(ignored)) linecore_pcm_effect(static_cast<uint8_t>(ignored));
            tickMax = std::max(tickMax, static_cast<uint32_t>(esp_timer_get_time() - start));
        });

#ifdef CONFIG_LINECORE_LED
        if (producerFrame && frames && CONFIG_LINECORE_PIXELS > 0 &&
            (now - previousFrame >= 33334 || lastBlackout != console.blackout())) {
            auto start = esp_timer_get_time();
            console.draw(producerFrame->pixels.data(), CONFIG_LINECORE_PIXELS);
            lc::limitDisplay(producerFrame->pixels.data(), CONFIG_LINECORE_PIXELS,
                {console.brightness(), CONFIG_LINECORE_BUDGET_MA,
                 CONFIG_LINECORE_IDLE_MA, CONFIG_LINECORE_CHANNEL_MA, console.blackout()});
            xQueueOverwrite(frames, producerFrame);
            previousFrame = now;
            lastBlackout = console.blackout();
            renderMax = std::max(renderMax, static_cast<uint32_t>(esp_timer_get_time() - start));
        }
#else
        (void)previousFrame;
        (void)lastBlackout;
#endif
        if (console.brightness() == savedBrightness) {
            brightnessChanged = 0;
        } else if (!brightnessChanged) {
            brightnessChanged = now;
        } else if (hasSettings && now - brightnessChanged >= 2000000) {
            const auto next = console.brightness();
            auto result = nvs_set_u8(settings, "brightness", next);
            if (result == ESP_OK) result = nvs_commit(settings);
            if (result == ESP_OK) savedBrightness = next;
            else ESP_LOGW(Tag, "Brightness save failed with %s", esp_err_to_name(result));
            brightnessChanged = now;
        }
        if (now - previousLog >= 5000000) {
            ESP_LOGI(Tag, "heap=%u min=%u largest=%u game_stack=%u led_stack=%u bt_stack=%u "
                "tick_us=%" PRIu32 " render_us=%" PRIu32 " led_us=%" PRIu32
                " input_queue_us=%" PRIu32 " input_overflow=%" PRIu32
                " led_errors=%" PRIu32 " skipped_ticks=%" PRIu64 " discarded_us=%" PRIu64,
                unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                unsigned(uxTaskGetStackHighWaterMark(nullptr)),
                unsigned(ledTaskHandle ? uxTaskGetStackHighWaterMark(ledTaskHandle) : 0),
                unsigned(uxTaskGetStackHighWaterMark(bluetoothTaskHandle)),
                tickMax, renderMax, ledMaxUs.load(), inputMax, overflow.load(), ledErrors.load(),
                clock.skippedTicks(), clock.discardedUs());
            linecore_pcm_report();
            previousLog = now;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
} // namespace

extern "C" void linecore_submit_pad(const pad_report_t* report) {
    if (xQueueSend(pads, report, 0)) return;
    ++overflow;
    xQueueReset(pads);
    for (uint8_t p = 0; p < 2; ++p) {
        pad_report_t released{};
        released.timestamp_us = report->timestamp_us;
        released.player = p;
        xQueueSend(pads, &released, 0);
    }
    xQueueSend(pads, report, 0);
}

extern "C" void app_main() {
    bluetoothTaskHandle = xTaskGetCurrentTaskHandle();
    pads = xQueueCreateStatic(QueueDepth, sizeof(pad_report_t), padBytes, &padStorage);
#ifdef CONFIG_LINECORE_LED
    producerFrame = new (std::nothrow) Frame;
    if (producerFrame) frames = xQueueCreate(1, sizeof(Frame));
    if (!frames) {
        delete producerFrame;
        producerFrame = nullptr;
        ESP_LOGW(Tag, "Frame allocation failed. LED output disabled.");
    }
#endif
    hasSettings = nvs_flash_init() == ESP_OK &&
        nvs_open("linecore", NVS_READWRITE, &settings) == ESP_OK;
    uint8_t level = 0;
    if (hasSettings && nvs_get_u8(settings, "brightness", &level) == ESP_OK)
        console.brightness(std::min<uint8_t>(level, 8));
    if (xTaskCreatePinnedToCore(ledTask, "LED", 4096, &stripLimits, 3, &ledTaskHandle, 1) != pdPASS ||
        xTaskCreatePinnedToCore(gameTask, "game", 6144, nullptr, 4, nullptr, 1) != pdPASS) {
        ESP_LOGE(Tag, "Task allocation failed");
        return;
    }
    linecore_pcm_init();
    linecore_start_bluetooth();
}

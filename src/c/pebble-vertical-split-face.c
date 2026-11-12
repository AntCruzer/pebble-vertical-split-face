#include <pebble.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// Vertical Split -- Pebble Time 2 / emery (200 x 228).
// All content is rendered by one Layer; no image/font resources are required.

#define DIVIDER_X     114
#define RIGHT_ICON_X  125
#define RIGHT_TEXT_X  151
#define DIGIT_SCALE   8

static Window *s_window;
static Layer *s_face_layer;

// vars with temporary '--' string
static char s_hours[3]        = "--";
static char s_minutes[3]      = "--";
static char s_date[16]        = "";
static char s_steps_text[12]  = "--";
static char s_heart_text[8]   = "--";
static char s_watch_text[8]   = "--";
static char s_phone_text[8]   = "--";

// status vars
static int s_watch_percent    = 0;
static bool s_watch_charging  = false;
static int s_phone_percent    = -1;       // -1 means unknown, never a made-up reading.
static bool s_phone_charging  = false;
static bool s_connected       = false;


//////////* GRAPHICS *//////////


// Five-column by seven-row block numerals; each pixel is scaled to 8 x 8.
// Storing the glyphs in flash avoids custom font or image resources.
static const uint8_t DIGITS[10][7] = {
  {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e}, // 0
  {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}, // 1
  {0x1e, 0x01, 0x01, 0x0e, 0x10, 0x10, 0x1f}, // 2
  {0x1e, 0x01, 0x01, 0x0e, 0x01, 0x01, 0x1e}, // 3
  {0x12, 0x12, 0x12, 0x1f, 0x02, 0x02, 0x02}, // 4
  {0x1f, 0x10, 0x10, 0x1e, 0x01, 0x01, 0x1e}, // 5
  {0x0f, 0x10, 0x10, 0x1e, 0x11, 0x11, 0x0e}, // 6
  {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
  {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}, // 8
  {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x01, 0x1e}  // 9
};

static void draw_digit(GContext *ctx, char digit, int x, int y) {
  if (digit < '0' || digit > '9') return;
  const uint8_t *glyph = DIGITS[digit - '0'];
  for (int row = 0; row < 7; row++) {
    for (int col = 0; col < 5; col++) {
      if (glyph[row] & (1 << (4 - col))) {
        graphics_fill_rect(ctx,
                           GRect(x + col * DIGIT_SCALE,
                                 y + row * DIGIT_SCALE,
                                 DIGIT_SCALE, DIGIT_SCALE),
                           0, GCornerNone);
      }
    }
  }
}

static void draw_two_digits(GContext *ctx, const char *digits, int x, int y) {
  draw_digit(ctx, digits[0], x, y);
  draw_digit(ctx, digits[1], x + 5 * DIGIT_SCALE + 6, y);
}

/* WATCH ICON */

static void draw_watch_icon(GContext *ctx, int x, int y) {

  // Draw watch case
  graphics_draw_rect(ctx, GRect(x + 4, y + 5, 14, 18));
  graphics_draw_rect(ctx, GRect(x + 6, y + 7, 10, 14));

  // Draw watch straps
  graphics_fill_rect(ctx, GRect(x + 8, y + 2, 6, 3), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(x + 8, y + 23, 6, 3), 0, GCornerNone);

  // Subtle charging mark on the watch icon, not a fabricated battery level.
  if (s_watch_charging) {
    graphics_draw_line(ctx, GPoint(x + 12, y + 9), GPoint(x + 9, y + 15));
    graphics_draw_line(ctx, GPoint(x + 9, y + 15), GPoint(x + 13, y + 15));
    graphics_draw_line(ctx, GPoint(x + 13, y + 15), GPoint(x + 10, y + 19));
  }
}

/* PHONE ICON */

static void draw_phone_icon(GContext *ctx, int x, int y) {
  graphics_draw_round_rect(ctx, GRect(x + 5, y + 1, 13, 25), 2);
  graphics_draw_line(ctx, GPoint(x + 9, y + 4), GPoint(x + 14, y + 4));
  graphics_draw_line(ctx, GPoint(x + 10, y + 23), GPoint(x + 13, y + 23));

  if (!s_connected) {
    graphics_draw_line(ctx, GPoint(x + 3, y + 23), GPoint(x + 20, y + 4));
  } else if (s_phone_charging) {
    graphics_draw_line(ctx, GPoint(x + 13, y + 9), GPoint(x + 9, y + 14));
    graphics_draw_line(ctx, GPoint(x + 9, y + 14), GPoint(x + 13, y + 14));
    graphics_draw_line(ctx, GPoint(x + 13, y + 14), GPoint(x + 10, y + 19));
  }
}

/* STEPS ICON */

static void draw_steps_icon(GContext *ctx, int x, int y) {
  // Two tiny opposing footprints, drawn in solid monochrome.
  graphics_fill_rect(ctx, GRect(x + 3, y + 9, 6, 13), 2, GCornersAll);
  graphics_fill_circle(ctx, GPoint(x + 6, y + 6), 3);
  graphics_fill_rect(ctx, GRect(x + 13, y + 5, 6, 13), 2, GCornersAll);
  graphics_fill_circle(ctx, GPoint(x + 16, y + 20), 3);
}

static void draw_heart_icon(GContext *ctx, int x, int y) {
  // An 18 x 13 pixel heart; each # is a 1 x 1 filled pixel.
  static const char *rows[] = {
    "  ####  ####  ",
    " ###### ######",
    "##############",
    "##############",
    "##############",
    " ############ ",
    "  ##########  ",
    "   ########   ",
    "    ######    ",
    "     ####     ",
    "      ##      "
  };
  for (int row = 0; row < 11; row++) {
    for (int col = 0; rows[row][col] != '\0'; col++) {
      if (rows[row][col] == '#') {
        graphics_fill_rect(ctx, GRect(x + 3 + col, y + 6 + row, 1, 1),
                           0, GCornerNone);
      }
    }
  }
}

static void draw_metric_text(GContext *ctx, const char *text, int y) {
  graphics_draw_text(ctx, text,
                     fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                     GRect(RIGHT_TEXT_X, y, 48, 28),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
}

static void face_update_proc(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_text_color(ctx, GColorWhite);

  // The central divide and oversized stacked time mirror the reference.
  graphics_draw_line(ctx, GPoint(DIVIDER_X, 18), GPoint(DIVIDER_X, 212));
  draw_two_digits(ctx, s_hours, 16, 37);
  draw_two_digits(ctx, s_minutes, 16, 106);

  graphics_draw_text(ctx, s_date,
                     fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(4, 183, DIVIDER_X - 8, 34),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);

  // Four aligned rows, deliberately without additional dividers or labels.
  draw_watch_icon(ctx, RIGHT_ICON_X, 26);
  draw_metric_text(ctx, s_watch_text, 29);

  draw_phone_icon(ctx, RIGHT_ICON_X, 74);
  draw_metric_text(ctx, s_phone_text, 77);

  draw_steps_icon(ctx, RIGHT_ICON_X, 123);
  draw_metric_text(ctx, s_steps_text, 126);

  draw_heart_icon(ctx, RIGHT_ICON_X, 171);
  draw_metric_text(ctx, s_heart_text, 174);
}

//////////* END OF GRAPHICS *//////////

static void update_clock(const struct tm *now) {

  // numeric hour to display based on style
  const int hour = clock_is_24h_style() ? now->tm_hour
                                      : ((now->tm_hour % 12) ? now->tm_hour % 12 : 12);

  /* DISPLAY */   
  
  // hour
  snprintf(s_hours, sizeof(s_hours), "%02d", hour);

  // minutes
  snprintf(s_minutes, sizeof(s_minutes), "%02d", now->tm_min);

  // date
  strftime(s_date, sizeof(s_date), "%a %d", now);

  // redraw contents within the s_face_layer
  layer_mark_dirty(s_face_layer);

}

// callback function for timer service
static void tick_handler(struct tm *now, TimeUnits changed) {
  update_clock(now);
}

static void battery_handler(BatteryChargeState state) {
  s_watch_percent = state.charge_percent;
  s_watch_charging = state.is_charging;
  
  snprintf(s_watch_text, sizeof(s_watch_text), "%d%%", s_watch_percent);
  
  // redraw contents within the s_face_layer
  layer_mark_dirty(s_face_layer);
}

static void connection_handler(bool connected) {

  s_connected = connected;

  if (!connected) {

    s_phone_percent = -1;       // only display guaranteed read data
    s_phone_charging = false;
  }

  if (!connected) {

    // no phone connected
    snprintf(s_phone_text, sizeof(s_phone_text), "OFF");
  } else if (s_phone_percent >= 0) {

    // phone percentage to display
    snprintf(s_phone_text, sizeof(s_phone_text), "%d%%", s_phone_percent);
  } else {

    // CURRENT RESULT WHILE PHONE CONNECTED
    snprintf(s_phone_text, sizeof(s_phone_text), "--");
  }
  layer_mark_dirty(s_face_layer);
}

// In use if health persmissions are granted
#ifdef PBL_HEALTH

static void refresh_health(void) {

  const time_t now = time(NULL);

  HealthServiceAccessibilityMask steps_available =
      health_service_metric_accessible(HealthMetricStepCount, now, now);

  if (steps_available & HealthServiceAccessibilityMaskAvailable) {

    uint32_t count = (uint32_t)health_service_sum_today(HealthMetricStepCount);

    if (count < 1000) {

      // no comma
      snprintf(s_steps_text, sizeof(s_steps_text), "%lu", (unsigned long)count);
    } else if (count < 10000) {

      // with comma
      snprintf(s_steps_text, sizeof(s_steps_text), "%lu,%03lu",
               (unsigned long)(count / 1000), (unsigned long)(count % 1000));
    } else {

      // thousands range
      snprintf(s_steps_text, sizeof(s_steps_text), "%lu.%luk",
               (unsigned long)(count / 1000), (unsigned long)((count % 1000) / 100));
    }
  } else {
    snprintf(s_steps_text, sizeof(s_steps_text), "--");
  }

  HealthServiceAccessibilityMask heart_available =
      health_service_metric_accessible(HealthMetricHeartRateBPM, now, now);
      
  APP_LOG(
    APP_LOG_LEVEL_INFO,
    "Heart rate accessibility: %d",
    (int)heart_available
  );
  if (heart_available & HealthServiceAccessibilityMaskAvailable) {
    HealthValue bpm = health_service_peek_current_value(HealthMetricHeartRateBPM);
    
  APP_LOG(
    APP_LOG_LEVEL_INFO,
    "Heart rate reading: %ld",
    (long)bpm
  );

    if (bpm > 0) {
      snprintf(s_heart_text, sizeof(s_heart_text), "%lu", (unsigned long)bpm);
    } else {
      snprintf(s_heart_text, sizeof(s_heart_text), "--");
    }
  } else {
    snprintf(s_heart_text, sizeof(s_heart_text), "--");
  }
  layer_mark_dirty(s_face_layer);
}

static void health_handler(HealthEventType event, void *context) {
  if (event == HealthEventMovementUpdate ||
      event == HealthEventHeartRateUpdate ||
      event == HealthEventSignificantUpdate) {
    refresh_health();
  }
}
#endif

static void inbox_received(DictionaryIterator *iter, void *context) {

  // Optional phone-side producer; see src/pkjs/index.js.
  Tuple *battery = dict_find(iter, MESSAGE_KEY_PhoneBattery);
  Tuple *charging = dict_find(iter, MESSAGE_KEY_PhoneCharging);
  if (battery) {
    int value = battery->value->int32;
    if (value >= 0 && value <= 100) {
      s_phone_percent = value;
    }
  }
  if (charging) {
    s_phone_charging = charging->value->int32 != 0;
    APP_LOG(
    APP_LOG_LEVEL_INFO,
    "Phone charging: %d",
    s_phone_charging
  );

  }
  connection_handler(s_connected);
}

static void init(void) {

  // root layer
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  Layer *root = window_get_root_layer(s_window);

  // app layer
  s_face_layer = layer_create(layer_get_bounds(root));

  layer_set_update_proc(s_face_layer, face_update_proc);
  layer_add_child(root, s_face_layer);

  const time_t now = time(NULL);
  update_clock(localtime(&now));

  battery_handler(battery_state_service_peek());
  connection_handler(connection_service_peek_pebble_app_connection());

  /* Service Subscriptions */
  
  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);  // time freq. every minute
  battery_state_service_subscribe(battery_handler);
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = connection_handler
  });

#ifdef PBL_HEALTH
  refresh_health();
  if (!health_service_events_subscribe(health_handler, NULL)) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Health event subscription unavailable");
  }
#endif

  app_message_register_inbox_received(inbox_received);
  AppMessageResult result = app_message_open(128, 64);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "AppMessage unavailable: %d", (int)result);
  }

  // Display message to user
  window_stack_push(s_window, true);
}

static void deinit(void) {
  
  app_message_deregister_callbacks();
  
#ifdef PBL_HEALTH
  health_service_events_unsubscribe();

#endif
  connection_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();

  // destoy base and face layers
  layer_destroy(s_face_layer);
  window_destroy(s_window);

}

int main(void) {

  // app setup
  init();

  // main lifecycle stage
  app_event_loop();

  // app exit/clean up 
  deinit();
}

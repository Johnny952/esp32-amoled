/*
 * SPDX-FileCopyrightText: 2024-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

/**
 * This header file and the headers it includes use C++ syntax and can only be included in .cpp files.
 */

/* C-standard */
#include "esp_brookesia.h"

/* GUI */
/* GUI - lvgl */
#include "style/esp_brookesia_gui_style.hpp"
#include "style/esp_brookesia_gui_stylesheet_manager.hpp"
#include "gui/lvgl/esp_brookesia_lv_helper.hpp"

/* Systems */
/* Systems - Core */
#include "systems/base/esp_brookesia_base_context.hpp"
/* Systems - Phone */
#if ESP_BROOKESIA_SYSTEMS_ENABLE_PHONE
#   include "systems/phone/esp_brookesia_phone.hpp"
#   include "systems/phone/stylesheets/esp_brookesia_phone_stylesheets.hpp"
#endif

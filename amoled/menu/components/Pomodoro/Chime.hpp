#pragma once

namespace esp_brookesia::apps::chime {

// Toca la campanilla varias veces en segundo plano, hasta stop(). Si otra app usa el altavoz, reintenta.
void start();
void stop();

} // namespace esp_brookesia::apps::chime

#include "WakePhrase.hpp"

#include <algorithm>

#include "nvs.h"

namespace esp_brookesia::apps::wake_phrase {

namespace {

constexpr char NAMESPACE[] = "wake_phrase";
constexpr char MODEL_KEY[] = "model";
constexpr char SENSITIVITY_KEY[] = "sensitivity";
constexpr int DEFAULT_SENSITIVITY = 1;
constexpr float FACTORS[SENSITIVITY_LEVELS] = {0.90f, 1.0f, 1.12f};

class Storage {
public:
    explicit Storage(nvs_open_mode_t mode) : _error(nvs_open(NAMESPACE, mode, &_handle)) {}
    ~Storage()
    {
        if (_error == ESP_OK) {
            nvs_close(_handle);
        }
    }
    Storage(const Storage &) = delete;
    Storage &operator=(const Storage &) = delete;

    esp_err_t error() const { return _error; }
    nvs_handle_t handle() const { return _handle; }
    esp_err_t commit(esp_err_t result) const { return result == ESP_OK ? nvs_commit(_handle) : result; }

private:
    nvs_handle_t _handle = 0;
    esp_err_t _error;
};

} // namespace

bool exists()
{
    Storage storage(NVS_READONLY);
    size_t size = 0;
    return storage.error() == ESP_OK &&
           nvs_get_blob(storage.handle(), MODEL_KEY, nullptr, &size) == ESP_OK && size > 0;
}

bool load(PhraseModel &model)
{
    Storage storage(NVS_READONLY);
    size_t size = 0;
    if (storage.error() != ESP_OK ||
            nvs_get_blob(storage.handle(), MODEL_KEY, nullptr, &size) != ESP_OK || size == 0) {
        return false;
    }
    std::vector<uint8_t> data(size);
    return nvs_get_blob(storage.handle(), MODEL_KEY, data.data(), &size) == ESP_OK &&
           model.deserialize(data.data(), size);
}

esp_err_t save(const PhraseModel &model)
{
    Storage storage(NVS_READWRITE);
    if (storage.error() != ESP_OK) {
        return storage.error();
    }
    const std::vector<uint8_t> data = model.serialize();
    return storage.commit(nvs_set_blob(storage.handle(), MODEL_KEY, data.data(), data.size()));
}

esp_err_t erase()
{
    Storage storage(NVS_READWRITE);
    if (storage.error() != ESP_OK) {
        return storage.error();
    }
    return storage.commit(nvs_erase_key(storage.handle(), MODEL_KEY));
}

int sensitivity()
{
    Storage storage(NVS_READONLY);
    uint8_t level = DEFAULT_SENSITIVITY;
    if (storage.error() == ESP_OK) {
        (void)nvs_get_u8(storage.handle(), SENSITIVITY_KEY, &level);
    }
    return level < SENSITIVITY_LEVELS ? level : DEFAULT_SENSITIVITY;
}

esp_err_t set_sensitivity(int level)
{
    Storage storage(NVS_READWRITE);
    if (storage.error() != ESP_OK) {
        return storage.error();
    }
    const auto value = static_cast<uint8_t>(std::clamp(level, 0, SENSITIVITY_LEVELS - 1));
    return storage.commit(nvs_set_u8(storage.handle(), SENSITIVITY_KEY, value));
}

float threshold(const PhraseModel &model)
{
    return model.threshold() * FACTORS[sensitivity()];
}

} // namespace esp_brookesia::apps::wake_phrase

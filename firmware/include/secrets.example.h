// Example compile-time secrets. Copy this file to secrets.h (gitignored) and
// fill in the real values; never commit secrets.h. These values are public:
// config.h refuses to build a firmware that still uses them.
#pragma once

// Static 6-digit BLE pairing passkey (display-only IO capability), numeric
// because NimBLE takes it as uint32_t. Change it in secrets.h.
constexpr uint32_t BLE_PASSKEY = 123456;

// Token required in the X-Upload-Token header of POST /upload.
// Must not be empty and must not stay "change-me" (config.h checks both).
// Use the same value as UPLOAD_TOKEN in the relay's relay.env.
constexpr char UPLOAD_TOKEN[] = "change-me";

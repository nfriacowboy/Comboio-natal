// Example compile-time secrets. Copy this file to secrets.h (gitignored) and
// fill in the real values; never commit secrets.h.
#pragma once

// Static 6-digit BLE pairing passkey (display-only IO capability), numeric
// because NimBLE takes it as uint32_t. Change it in secrets.h.
constexpr uint32_t BLE_PASSKEY = 123456;

// Token required in the X-Upload-Token header of POST /upload.
// Empty means "no token required" (development only).
constexpr char UPLOAD_TOKEN[] = "change-me";

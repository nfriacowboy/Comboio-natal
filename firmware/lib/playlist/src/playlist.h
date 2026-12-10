// Track list with sequential and shuffle navigation (pure C++17, host-testable).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class Playlist {
  public:
    explicit Playlist(std::size_t maxTracks = 200, std::size_t maxNameLen = 63);

    // True for file names ending in ".mp3" (case-insensitive), rejecting hidden
    // names (leading '.'), empty names and near misses such as ".mp3.part".
    static bool isMp3(const std::string &name);

    // Adds a track; false when the name is invalid, a duplicate, or the list is full.
    bool add(const std::string &name);
    void clear();
    std::size_t size() const { return tracks_.size(); }
    bool empty() const { return tracks_.empty(); }
    // Empty string when the index is out of range.
    std::string name(std::size_t index) const;

    // Case-insensitive sort, raw bytes as tie-break; current reset to 0 (or -1).
    void sort();

    // Current index, -1 when empty.
    int current() const { return current_; }
    // Index of an exact track name, -1 when absent.
    int indexOf(const std::string &name) const;
    // False (and unchanged) when out of range.
    bool select(std::size_t index);
    // New index, -1 when empty; sequential navigation wraps around.
    int next();
    int prev();

    // Enables/disables shuffle. Enabling rebuilds the order from the current
    // track; disabling keeps the current track.
    void setShuffle(bool enabled, uint32_t seed = 0);
    bool shuffle() const { return shuffle_; }

  private:
    static constexpr int kNoTrack = -1;

    uint32_t nextRandom();
    void buildOrder(std::size_t first);
    void rebuildOrderForCurrent();

    std::vector<std::string> tracks_;
    std::size_t maxTracks_;
    std::size_t maxNameLen_;
    int current_ = kNoTrack;

    bool shuffle_ = false;
    uint32_t rngState_ = 0;
    std::vector<std::size_t> order_;
    std::size_t pos_ = 0;
};

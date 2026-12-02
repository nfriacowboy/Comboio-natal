#include "playlist.h"

#include <algorithm>
#include <cctype>

namespace {

char toLowerChar(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool caseInsensitiveLess(const std::string &a, const std::string &b) {
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        const char ca = toLowerChar(a[i]);
        const char cb = toLowerChar(b[i]);
        if (ca != cb) {
            return ca < cb;
        }
    }
    if (a.size() != b.size()) {
        return a.size() < b.size();
    }
    return a < b; // same text ignoring case: tie-break on raw bytes
}

} // namespace

Playlist::Playlist(std::size_t maxTracks, std::size_t maxNameLen)
    : maxTracks_(maxTracks), maxNameLen_(maxNameLen) {}

bool Playlist::isMp3(const std::string &name) {
    if (name.size() <= 4 || name.front() == '.') {
        return false;
    }
    const std::string ext = name.substr(name.size() - 4);
    return toLowerChar(ext[0]) == '.' && toLowerChar(ext[1]) == 'm' &&
           toLowerChar(ext[2]) == 'p' && toLowerChar(ext[3]) == '3';
}

bool Playlist::add(const std::string &name) {
    if (!isMp3(name) || name.size() > maxNameLen_ ||
        tracks_.size() >= maxTracks_) {
        return false;
    }
    if (std::find(tracks_.begin(), tracks_.end(), name) != tracks_.end()) {
        return false;
    }
    tracks_.push_back(name);
    if (current_ == kNoTrack) {
        current_ = 0;
    }
    if (shuffle_) {
        rebuildOrderForCurrent();
    }
    return true;
}

void Playlist::clear() {
    tracks_.clear();
    order_.clear();
    pos_ = 0;
    current_ = kNoTrack;
}

std::string Playlist::name(std::size_t index) const {
    return index < tracks_.size() ? tracks_[index] : std::string();
}

void Playlist::sort() {
    std::stable_sort(tracks_.begin(), tracks_.end(), caseInsensitiveLess);
    current_ = tracks_.empty() ? kNoTrack : 0;
    if (shuffle_ && !tracks_.empty()) {
        buildOrder(0);
    } else {
        order_.clear();
        pos_ = 0;
    }
}

int Playlist::indexOf(const std::string &name) const {
    for (std::size_t i = 0; i < tracks_.size(); ++i) {
        if (tracks_[i] == name) {
            return static_cast<int>(i);
        }
    }
    return kNoTrack;
}

bool Playlist::select(std::size_t index) {
    if (index >= tracks_.size()) {
        return false;
    }
    current_ = static_cast<int>(index);
    if (shuffle_) {
        buildOrder(index);
    }
    return true;
}

int Playlist::next() {
    if (tracks_.empty()) {
        return kNoTrack;
    }
    const std::size_t n = tracks_.size();
    if (!shuffle_) {
        current_ = static_cast<int>((static_cast<std::size_t>(current_) + 1) % n);
        return current_;
    }
    if (pos_ + 1 >= order_.size()) {
        // New cycle: a fresh permutation whose first entry differs from the
        // track just played (when there is more than one track).
        const int lastPlayed = current_;
        std::size_t first = nextRandom() % n;
        if (n > 1 && static_cast<int>(first) == lastPlayed) {
            first = (first + 1) % n;
        }
        buildOrder(first);
    } else {
        ++pos_;
    }
    current_ = static_cast<int>(order_[pos_]);
    return current_;
}

int Playlist::prev() {
    if (tracks_.empty()) {
        return kNoTrack;
    }
    if (!shuffle_) {
        const std::size_t n = tracks_.size();
        current_ = static_cast<int>((static_cast<std::size_t>(current_) + n - 1) % n);
        return current_;
    }
    if (pos_ == 0) {
        pos_ = order_.size() - 1;
    } else {
        --pos_;
    }
    current_ = static_cast<int>(order_[pos_]);
    return current_;
}

void Playlist::setShuffle(bool enabled, uint32_t seed) {
    if (!enabled) {
        shuffle_ = false;
        order_.clear();
        pos_ = 0;
        return;
    }
    shuffle_ = true;
    rngState_ = seed == 0 ? 0x9e3779b9u : seed;
    if (tracks_.empty()) {
        order_.clear();
        pos_ = 0;
        return;
    }
    buildOrder(static_cast<std::size_t>(current_ < 0 ? 0 : current_));
}

uint32_t Playlist::nextRandom() {
    uint32_t x = rngState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return x;
}

// order_ becomes a permutation of all tracks with `first` at position 0.
void Playlist::buildOrder(std::size_t first) {
    const std::size_t n = tracks_.size();
    order_.clear();
    order_.reserve(n);
    if (n == 0 || first >= n) {
        pos_ = 0;
        return;
    }
    order_.push_back(first);
    for (std::size_t i = 0; i < n; ++i) {
        if (i != first) {
            order_.push_back(i);
        }
    }
    // Fisher-Yates over positions 1..n-1.
    for (std::size_t i = order_.size() - 1; i > 1; --i) {
        const std::size_t j = 1 + nextRandom() % i;
        std::swap(order_[i], order_[j]);
    }
    pos_ = 0;
}

void Playlist::rebuildOrderForCurrent() {
    if (!shuffle_ || tracks_.empty()) {
        return;
    }
    buildOrder(static_cast<std::size_t>(current_ < 0 ? 0 : current_));
}

#include <unity.h>

#include <set>
#include <string>
#include <vector>

#include <playlist.h>

namespace {

Playlist makeTenTracks() {
    Playlist p;
    for (int i = 0; i < 10; ++i) {
        p.add("t" + std::to_string(i) + ".mp3");
    }
    return p;
}

std::set<int> collectCycle(Playlist &p, int count) {
    std::set<int> seen;
    seen.insert(p.current());
    for (int i = 1; i < count; ++i) {
        seen.insert(p.next());
    }
    return seen;
}

} // namespace

void test_is_mp3() {
    TEST_ASSERT_TRUE(Playlist::isMp3("song.mp3"));
    TEST_ASSERT_TRUE(Playlist::isMp3("A.MP3"));
    TEST_ASSERT_TRUE(Playlist::isMp3("b.Mp3"));
    TEST_ASSERT_FALSE(Playlist::isMp3(".mp3.part"));
    TEST_ASSERT_FALSE(Playlist::isMp3("mp3"));
    TEST_ASSERT_FALSE(Playlist::isMp3(".mp3x"));
    TEST_ASSERT_FALSE(Playlist::isMp3(""));
    TEST_ASSERT_FALSE(Playlist::isMp3("._x.mp3"));
    TEST_ASSERT_FALSE(Playlist::isMp3(".mp3"));
    TEST_ASSERT_FALSE(Playlist::isMp3("x.mp3x"));
}

void test_add_rejects() {
    Playlist p(3, 10);
    TEST_ASSERT_TRUE(p.add("a.mp3"));
    TEST_ASSERT_FALSE(p.add("a.mp3"));            // duplicate
    TEST_ASSERT_FALSE(p.add("b.wav"));            // not an mp3
    TEST_ASSERT_FALSE(p.add("toolongname.mp3"));  // > maxNameLen (10)
    TEST_ASSERT_FALSE(p.add(""));                 // empty
    TEST_ASSERT_TRUE(p.add("b.mp3"));
    TEST_ASSERT_TRUE(p.add("c.mp3"));
    TEST_ASSERT_FALSE(p.add("d.mp3"));            // cap reached
    TEST_ASSERT_EQUAL_UINT(3, p.size());
    TEST_ASSERT_EQUAL_STRING("b.mp3", p.name(1).c_str());
}

void test_sort_case_insensitive() {
    Playlist p;
    p.add("b.mp3");
    p.add("A.mp3");
    p.add("a.mp3");
    p.add("B.mp3");
    p.add("c.mp3");
    p.sort();
    TEST_ASSERT_EQUAL_UINT(5, p.size());
    TEST_ASSERT_EQUAL_STRING("A.mp3", p.name(0).c_str());
    TEST_ASSERT_EQUAL_STRING("a.mp3", p.name(1).c_str());
    TEST_ASSERT_EQUAL_STRING("B.mp3", p.name(2).c_str());
    TEST_ASSERT_EQUAL_STRING("b.mp3", p.name(3).c_str());
    TEST_ASSERT_EQUAL_STRING("c.mp3", p.name(4).c_str());
    TEST_ASSERT_EQUAL_INT(0, p.current());
}

void test_empty_list() {
    Playlist p;
    TEST_ASSERT_TRUE(p.empty());
    TEST_ASSERT_EQUAL_UINT(0, p.size());
    TEST_ASSERT_EQUAL_INT(-1, p.current());
    TEST_ASSERT_EQUAL_INT(-1, p.next());
    TEST_ASSERT_EQUAL_INT(-1, p.prev());
    TEST_ASSERT_FALSE(p.select(0));
    TEST_ASSERT_EQUAL_STRING("", p.name(0).c_str());
}

void test_next_prev_wrap() {
    Playlist p;
    p.add("a.mp3");
    p.add("b.mp3");
    p.add("c.mp3");
    TEST_ASSERT_EQUAL_INT(0, p.current());
    TEST_ASSERT_EQUAL_INT(1, p.next());
    TEST_ASSERT_EQUAL_INT(2, p.next());
    TEST_ASSERT_EQUAL_INT(0, p.next());
    TEST_ASSERT_EQUAL_INT(2, p.prev());
}

void test_select_range() {
    Playlist p = makeTenTracks();
    TEST_ASSERT_TRUE(p.select(1));
    TEST_ASSERT_EQUAL_INT(1, p.current());
    TEST_ASSERT_FALSE(p.select(10));
    TEST_ASSERT_EQUAL_INT(1, p.current());
}

void test_shuffle_cycles() {
    Playlist p = makeTenTracks();
    p.setShuffle(true, 12345);
    TEST_ASSERT_EQUAL_INT(0, p.current()); // current track stays current

    const std::set<int> cycle1 = collectCycle(p, 10);
    TEST_ASSERT_EQUAL_UINT(10, cycle1.size());

    const int lastOfCycle1 = p.current();
    const int firstOfCycle2 = p.next();
    TEST_ASSERT_NOT_EQUAL(lastOfCycle1, firstOfCycle2);
    std::set<int> cycle2;
    cycle2.insert(firstOfCycle2);
    for (int i = 1; i < 10; ++i) {
        cycle2.insert(p.next());
    }
    TEST_ASSERT_EQUAL_UINT(10, cycle2.size());
}

void test_shuffle_deterministic() {
    Playlist a = makeTenTracks();
    Playlist b = makeTenTracks();
    a.setShuffle(true, 42);
    b.setShuffle(true, 42);
    for (int i = 0; i < 25; ++i) {
        TEST_ASSERT_EQUAL_INT(a.next(), b.next());
    }
}

void test_shuffle_prev() {
    Playlist reference = makeTenTracks();
    reference.setShuffle(true, 9);
    std::vector<int> order;
    order.push_back(reference.current());
    for (int i = 1; i < 10; ++i) {
        order.push_back(reference.next());
    }

    Playlist p = makeTenTracks();
    p.setShuffle(true, 9);
    TEST_ASSERT_EQUAL_INT(order[1], p.next());
    TEST_ASSERT_EQUAL_INT(order[2], p.next());
    TEST_ASSERT_EQUAL_INT(order[1], p.prev());
    TEST_ASSERT_EQUAL_INT(order[0], p.prev());
    TEST_ASSERT_EQUAL_INT(order[9], p.prev()); // wraps to the end of the permutation
}

void test_shuffle_off_keeps_current() {
    Playlist p = makeTenTracks();
    p.setShuffle(true, 5);
    p.next();
    const int current = p.next();
    p.setShuffle(false);
    TEST_ASSERT_FALSE(p.shuffle());
    TEST_ASSERT_EQUAL_INT(current, p.current());
    TEST_ASSERT_EQUAL_INT((current + 1) % 10, p.next());
}

void test_shuffle_select() {
    Playlist p = makeTenTracks();
    p.setShuffle(true, 3);
    TEST_ASSERT_TRUE(p.select(7));
    TEST_ASSERT_EQUAL_INT(7, p.current());
    const std::set<int> cycle = collectCycle(p, 10);
    TEST_ASSERT_EQUAL_UINT(10, cycle.size());
    TEST_ASSERT_EQUAL_UINT(1, cycle.count(7));
}

void test_shuffle_single_track() {
    Playlist p;
    p.add("only.mp3");
    p.setShuffle(true, 1);
    TEST_ASSERT_EQUAL_INT(0, p.current());
    TEST_ASSERT_EQUAL_INT(0, p.next());
    TEST_ASSERT_EQUAL_INT(0, p.next());
    TEST_ASSERT_EQUAL_INT(0, p.prev());
}

void test_add_while_shuffled() {
    Playlist p;
    p.setShuffle(true, 11);
    TEST_ASSERT_TRUE(p.add("a.mp3"));
    TEST_ASSERT_TRUE(p.add("b.mp3"));
    TEST_ASSERT_TRUE(p.add("c.mp3"));
    TEST_ASSERT_EQUAL_INT(0, p.current());
    const std::set<int> cycle = collectCycle(p, 3);
    TEST_ASSERT_EQUAL_UINT(3, cycle.size());
}

void test_index_of() {
    Playlist p;
    TEST_ASSERT_EQUAL_INT(-1, p.indexOf("a.mp3"));
    p.add("b.mp3");
    p.add("A.mp3");
    p.add("c.mp3");
    TEST_ASSERT_EQUAL_INT(1, p.indexOf("A.mp3"));
    TEST_ASSERT_EQUAL_INT(2, p.indexOf("c.mp3"));
    TEST_ASSERT_EQUAL_INT(-1, p.indexOf("a.mp3")); // case-sensitive exact match
    p.sort();
    TEST_ASSERT_EQUAL_INT(1, p.indexOf("b.mp3"));
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_is_mp3);
    RUN_TEST(test_add_rejects);
    RUN_TEST(test_sort_case_insensitive);
    RUN_TEST(test_empty_list);
    RUN_TEST(test_next_prev_wrap);
    RUN_TEST(test_select_range);
    RUN_TEST(test_shuffle_cycles);
    RUN_TEST(test_shuffle_deterministic);
    RUN_TEST(test_shuffle_prev);
    RUN_TEST(test_shuffle_off_keeps_current);
    RUN_TEST(test_shuffle_select);
    RUN_TEST(test_shuffle_single_track);
    RUN_TEST(test_add_while_shuffled);
    RUN_TEST(test_index_of);
    return UNITY_END();
}

#include "../src/model.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    Model m;
    model_init(&m);
    assert(m.detailed && m.bottom_player && !m.home_player);
    for (int i = 0; i < m.music_count; i++)
        assert(m.music[i] != NAV_ALL_ARTISTS); /* hidden at first (D268) */
    assert(!m.artists_all); /* the Artists page lists album artists at first (D269) */
    int ids[TRACK_COUNT];
    assert(selection(&m, (Item){ITEM_ARTIST, 0}, ids) == 16);
    for (int i = 0; i < 16; i++)
        assert(library[tracks[ids[i]].album].artist == 0);
    assert(toggle_pin(&m, (Item){ITEM_ARTIST, 1}));
    assert(pin_index(&m, (Item){ITEM_ARTIST, 1}) == 2);
    assert(toggle_pin(&m, (Item){ITEM_ARTIST, 1}));
    assert(pin_index(&m, (Item){ITEM_ARTIST, 1}) < 0);
    unsigned key = m.queue[m.current].key;
    int n = m.queue_count;
    assert(enqueue(&m, (Item){ITEM_ALBUM, 3}, true) == 5);
    assert(m.queue_count == n + 5 && m.queue[m.current].key == key);
    assert(m.queue[m.current + 1].track == library[3].first);
    queue_move(&m, 0, 5);
    assert(m.queue[m.current].key == key);
    queue_remove(&m, 0);
    assert(m.queue[m.current].key == key);
    assert(playlist_add(&m, 1, (Item){ITEM_ARTIST, 1}) == 10);
    assert(playlist_add(&m, 1, (Item){ITEM_ARTIST, 1}) == 0);
    assert(m.playlists[1].count == 15);
    for (int j = 0; j < 12; j++)
        enqueue(&m, (Item){ITEM_ARTIST, 0}, false);
    assert(m.queue_count <= QUEUE_MAX);
    while (m.queue_count)
        queue_remove(&m, 0);
    assert(!m.playing && m.current == 0);
    assert(!toggle_pin(&m, (Item){ITEM_TRACK, 999}));
    puts("OASIS_MODEL_OK selection pins queue_identity bounds playlist_dedup empty_queue");
    return 0;
}

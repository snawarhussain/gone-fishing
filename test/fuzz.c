/* Native fuzz driver for the engine, meant to be built with sanitizers:
     cat src/[0-9]*.c > engine/engine.c
     cc -O1 -g -fsanitize=address,undefined -o /tmp/gf_fuzz test/fuzz.c -lm && /tmp/gf_fuzz 1
   Random window sizes, keys, scales, places and agent updates; checks nothing but memory safety. */
#include "../engine/engine.c"

int main(int argc, char **argv) {
    unsigned seed = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
    int rounds = argc > 2 ? atoi(argv[2]) : 40;
    static const int keys[] = { ' ', ' ', ' ', ' ', K_LEFT, K_RIGHT, K_UP, K_DOWN, 'i', 'j', 'b', 'm', '?', K_ESC, K_ENTER, K_TAB, K_BTAB,
                                'p', 'w', '[', ']', 't', '-', '=', 'f', 'r', 'a', 'd', 'h', 'v' };
    srand(seed);
    gf_init((int)seed);
    strcpy(gf_scratch(), "gone-fishing 1\ncoins 99999\ngear 4 4 4 4\nloc 2\nunlocked 1 1 1 1\nlook 1 2\ntotal 3\nfish Roach|3|22.5\nfish Bogus|1|1\n");
    gf_load();
    unsigned long sum = 0;
    for (int round = 0; round < rounds; round++) {
        int c = 20 + rand() % 280, r = 8 + rand() % 92;
        if (round % 5 == 0) { c = 40 + rand() % 30; r = 12 + rand() % 8; }       /* short windows exercise the vertical camera */
        gf_resize(c, r);
        if (rand() % 3 == 0) gf_set(OPT_STYLE, rand() % 5);
        if (rand() % 3 == 0) gf_set(OPT_RAMP, rand() % 7);
        if (rand() % 4 == 0) gf_set(OPT_PLACE, rand() % 4);
        if (rand() % 4 == 0) gf_set(OPT_HOUR, rand() % 2400);
        if (rand() % 5 == 0) gf_set(OPT_SCALE, 125 + rand() % 300);
        if (rand() % 6 == 0) gf_set(OPT_TRUECOLOR, rand() % 2);
        gf_set(OPT_IDLE, rand() % 2);
        for (int f = 0; f < 240; f++) {
            if (rand() % 5 == 0) gf_key(keys[rand() % (int)(sizeof keys / sizeof keys[0])]);
            if (f % 40 == 0) {
                memset(gf_scratch(), 'x', 600);
                gf_agent(rand() % 4 - 0, rand() % 4 - 1, rand() % 6, rand() % 9000);
                gf_agent_event(rand() % 4, 1 + rand() % 3);
            }
            int n = gf_frame(10 + rand() % 60);
            const char *o = gf_out();
            for (int i = 0; i < n; i += 97) sum += (unsigned char)o[i];
        }
        (void)gf_save();
    }
    printf("fuzz seed %u ok, checksum %lu, caught %d\n", seed, sum, gf_get(6));
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#define TEMP_SIZE 65536
static struct {char name[512]; uint32_t size; uint8_t data[TEMP_SIZE];} scratch[352];
#include "saves.h"
int main(void) {
    assert(SAVE_END==sizeof scratch/sizeof *scratch);
    strcpy(scratch[7].name,"Z:/cache");
    assert(!pack_saves());
    int a=SAVE_FIRST;
    strcpy(scratch[a].name,"U:/slot");
    folder[a]=1;
    strcpy(scratch[a+1].name,"U:/slot/game.dat");
    scratch[a+1].size=SAVE_LIMIT;
    memset(contents(a+1),0xa5,SAVE_LIMIT);
    strcpy(scratch[a+3].name,"T:/system.dat");
    scratch[a+3].size=1;
    contents(a+3)[0]=42;
    size_t n=pack_saves();
    memset(scratch,0,sizeof scratch);
    memset(folder,0,sizeof folder);
    memset(save_bytes,0,sizeof save_bytes);
    assert(!unpack_saves(n-1));
    image[n-1]^=1;
    assert(!unpack_saves(n));
    image[n-1]^=1;
    assert(unpack_saves(n));
    assert(folder[a] && contents(lookup_save("t:/SYSTEM.dat"))[0]==42);
    assert(lookup_save("u:/Slot/Game.dat")==a+1);
    assert(contents(a+1)[SAVE_LIMIT-1]==0xa5 && scratch[a+1].size==SAVE_LIMIT);
    assert(!valid_name("Z:/cache") && !valid_name("U:/../x") && !valid_name("T:/"));
    assert(!unpack_saves(n)); // duplicate paths
    return 0;
}

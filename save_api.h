#include <emulibc.h>
#include <waterbox_slots.h>
ECL_INVISIBLE static size_t exported_size;
ECL_EXPORT int32_t GetSaveDataFileCount(void) {
    exported_size=pack_saves();
    return exported_size!=0;
}
ECL_EXPORT const char *GetSaveDataFileName(int32_t i) {return i==0?"5443000D.ngbs":NULL;}
ECL_EXPORT int64_t GetSaveDataFileSize(int32_t i) {return i==0?(int64_t)exported_size:-1;}
ECL_EXPORT const uint8_t *GetSaveDataFileBuffer(int32_t i) {return i==0?image:NULL;}
int import_saves(void) {
    image=alloc_invisible(IMAGE_SIZE);
    if(!image) return 0;
    if(!wbx_slot_count("savedata")) return 1;
    char name[1024];
    if(!wbx_slot_name("savedata",0,name,sizeof name)) return 0;
    FILE *f=fopen(name,"rb");
    if(!f) return 0;
    size_t len=fread(image,1,IMAGE_SIZE,f);
    int ok=fgetc(f)==EOF && !ferror(f) && unpack_saves(len);
    fclose(f);
    if(ok) fprintf(stderr,"NGB imported %zu save bytes, system.dat slot %d\n",len,lookup_save("T:/system.dat"));
    return ok;
}

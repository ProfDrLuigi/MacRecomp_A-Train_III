#ifndef MR_LANGUAGE_H
#define MR_LANGUAGE_H
#include <string.h>
// Numeric IDs are persisted in existing game and Construction Set preferences.
enum { MR_EN, MR_DE, MR_FR, MR_ES, MR_JA, MR_ZH, MR_NL, MR_EL, MR_IT, MR_LANGUAGES };
static inline int mr_language_id(const char *code){
    static const char *const codes[]={"en","de","fr","es","ja","zh","nl","el","it"};
    if(!strcmp(code,"zh-Hans")||!strcmp(code,"zh-CN"))return MR_ZH;
    for(int i=0;i<MR_LANGUAGES;i++)if(!strcmp(code,codes[i]))return i;
    return MR_EN;
}
static inline int mr_language_tag(int i){
    return i<2?7+i:i<4?10+i:16+i;
}
static inline int mr_language_for_tag(int tag){
    for(int i=0;i<MR_LANGUAGES;i++)if(mr_language_tag(i)==tag)return i;
    return -1;
}
const char *mr_extra_string(const char *key,int length);
int mr_text_columns(const char *s);
#endif

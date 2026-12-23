#ifndef MACRECOMP_NATIVE_TEXT_H
#define MACRECOMP_NATIVE_TEXT_H

#include <stdint.h>

typedef enum { MR_TEXT_LEFT, MR_TEXT_CENTER, MR_TEXT_RIGHT } MRTextAlignment;

void plat_ttf_text(uint32_t *frame,int width,int height,int x,int y,const char *text,int length,uint32_t argb);
int plat_ttf_textbox(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb);
int plat_ttf_aligned_box(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb,MRTextAlignment alignment);
int plat_ttf_paragraph(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb,MRTextAlignment alignment,double font_size);
int plat_ttf_linebox(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb);

#endif

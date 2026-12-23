#include "macrecomp/color_pict.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *data;
    size_t size, offset;
} Reader;

typedef struct {
    int top, left, bottom, right;
} PictureRect;

static const uint8_t *take(Reader *r, size_t count) {
    if (count > r->size-r->offset) return NULL;
    const uint8_t *p=r->data+r->offset;
    r->offset+=count;
    return p;
}
static unsigned be16(const uint8_t *p) {
    return ((unsigned)p[0]<<8)|p[1];
}
static int read_rect(Reader *r, PictureRect *rect) {
    const uint8_t *p=take(r,8);
    if (!p) return 0;
    *rect=(PictureRect){(int16_t)be16(p),(int16_t)be16(p+2),
                      (int16_t)be16(p+4),(int16_t)be16(p+6)};
    return 1;
}
static int equal_rect(PictureRect a, PictureRect b) {
    return a.top==b.top&&a.left==b.left&&a.bottom==b.bottom&&a.right==b.right;
}

/* Signed PackBits control bytes describe literal and repeated byte runs.
 * Each scanline is independently encoded and must expand to rowBytes. */
static int unpack_row(const uint8_t *src, size_t packed, uint8_t *dst, size_t raw) {
    size_t si=0, di=0;
    while (si<packed) {
        int ctrl=(int8_t)src[si++];
        if (ctrl>=0) {
            unsigned n=(unsigned)ctrl+1;
            if (n>packed-si||n>raw-di) return 0;
            memcpy(dst+di,src+si,n); si+=n; di+=n;
        } else if (ctrl!=-128) {
            unsigned n=(unsigned)(1-ctrl);
            if (si>=packed||n>raw-di) return 0;
            memset(dst+di,src[si++],n); di+=n;
        }
    }
    return di==raw;
}

int classic_color_pict_decode(const uint8_t *bytes, size_t length, ClassicColorPicture *result) {
    if (!result) return 0;
    *result=(ClassicColorPicture){0};
    if (!bytes) return 0;
    Reader r={bytes,length,0};
    PictureRect frame,bounds,source,destination;
    const uint8_t *p=take(&r,2); /* advisory picture length */
    if (!p||!read_rect(&r,&frame)) return 0;
    p=take(&r,6); /* VersionOp, version 2, HeaderOp */
    if (!p||be16(p)!=0x11||be16(p+2)!=0x2ff||be16(p+4)!=0xc00||!take(&r,24)) return 0;
    p=take(&r,4); /* clip region opcode and size */
    if (!p||be16(p)!=1||be16(p+2)<10||!take(&r,be16(p+2)-2)) return 0;
    p=take(&r,4);
    if (!p||be16(p)!=0x98||!(be16(p+2)&0x8000)) return 0;
    unsigned row_bytes=be16(p+2)&0x3fff;
    if (!read_rect(&r,&bounds)) return 0;
    /* PixMap follows the shared BitMap fields, excluding baseAddr. */
    p=take(&r,36);
    if (!p) return 0;
    unsigned pixel_type=be16(p+16), depth=be16(p+18);
    unsigned components=be16(p+20), component_size=be16(p+22);
    if (pixel_type!=0||components!=1||component_size!=depth||
        (depth!=1&&depth!=2&&depth!=4&&depth!=8)) return 0;
    int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    if (width<=0||height<=0||width>16384||height>16384||
        row_bytes<((unsigned)width*depth+7)/8||
        (uint64_t)width*height>16777216) return 0;

    p=take(&r,8); /* ColorTable seed, flags, last index */
    if (!p) return 0;
    unsigned flags=be16(p+4), count=be16(p+6)+1;
    if (!count||count>(1u<<depth)) return 0;
    uint32_t palette[256]={0};
    uint8_t palette_present[256]={0};
    for (unsigned i=0;i<count;i++) {
        p=take(&r,8);
        if (!p) return 0;
        unsigned index=(flags&0x8000)?i:be16(p);
        if (index>=(1u<<depth)) return 0;
        palette[index]=0xff000000u|((uint32_t)p[2]<<16)|((uint32_t)p[4]<<8)|p[6];
        palette_present[index]=1;
    }
    if (!read_rect(&r,&source)||!read_rect(&r,&destination)) return 0;
    p=take(&r,2);
    if (!p||be16(p)!=0||!equal_rect(source,bounds)||!equal_rect(destination,frame)||
        destination.right-destination.left!=width||
        destination.bottom-destination.top!=height) return 0;

    uint32_t *pixels=malloc((size_t)width*height*sizeof(*pixels));
    uint8_t *row=malloc(row_bytes);
    if (!pixels||!row) { free(pixels); free(row); return 0; }
    for (int y=0;y<height;y++) {
        if (row_bytes<8) {
            p=take(&r,row_bytes);
            if (!p) goto fail;
            memcpy(row,p,row_bytes);
        } else {
            p=take(&r,row_bytes>250?2:1);
            if (!p) goto fail;
            unsigned n=row_bytes>250?be16(p):p[0];
            p=take(&r,n);
            if (!p||!unpack_row(p,n,row,row_bytes)) goto fail;
        }
        for (int x=0;x<width;x++) {
            unsigned bit=(unsigned)x*depth;
            unsigned index=(row[bit/8]>>(8-depth-(bit%8)))&((1u<<depth)-1);
            if (!palette_present[index]) goto fail;
            pixels[(size_t)y*width+x]=palette[index];
        }
    }
    if ((r.offset&1)&&!take(&r,1)) goto fail;
    p=take(&r,2);
    if (!p||be16(p)!=0xff) goto fail;
    free(row);
    *result=(ClassicColorPicture){(unsigned)width,(unsigned)height,pixels};
    return 1;
fail:
    free(row); free(pixels);
    return 0;
}

void classic_color_pict_dispose(ClassicColorPicture *picture) {
    if (picture) {
        free(picture->pixels);
        *picture=(ClassicColorPicture){0};
    }
}

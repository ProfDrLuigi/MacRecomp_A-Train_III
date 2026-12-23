#ifndef MR_MAP_PROJECTION_H
#define MR_MAP_PROJECTION_H
#include <SDL.h>

// Only the world pass uses the tracking camera. A zero scale is the
// unmodified projection. Every batch is rebuilt before its next submission.
typedef struct { float x,y,sx,sy; } MRMapTransform;
extern MRMapTransform mr_map_transform;
static inline int mr_map_geometry(SDL_Renderer *renderer,SDL_Texture *texture,
                                  SDL_Vertex *v,int n,const int *indices,int count){
    MRMapTransform t=mr_map_transform;
    if(t.sx)for(int i=0;i<n;i++){
        v[i].position.x=t.x+t.sx*v[i].position.x;
        v[i].position.y=t.y+t.sy*v[i].position.y;
    }
    return SDL_RenderGeometry(renderer,texture,v,n,indices,count);
}
static inline int mr_map_copy(SDL_Renderer *renderer,SDL_Texture *texture,
                              const SDL_Rect *source,const SDL_FRect *dest){
    MRMapTransform t=mr_map_transform;
    SDL_FRect a=*dest;
    if(t.sx)a=(SDL_FRect){t.x+t.sx*a.x,t.y+t.sy*a.y,t.sx*a.w,t.sy*a.h};
    return SDL_RenderCopyF(renderer,texture,source,&a);
}
#endif

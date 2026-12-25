// Shared projected geometry for the runtime and atlas compiler.
struct P {double x,y; P operator+(P b)const{return{x+b.x,y+b.y};}P operator-(P b)const{return{x-b.x,y-b.y};}P operator*(double k)const{return{x*k,y*k};}};
using Col=unsigned;
static thread_local CGContextRef ctx;
void fill(Col c,double a=1){CGContextSetRGBFillColor(ctx,(c>>16)/255.,(c>>8&255)/255.,(c&255)/255.,a);}
void poly(initializer_list<P> v,Col c,double a=1){
 fill(c,a);auto p=v.begin();CGContextBeginPath(ctx);CGContextMoveToPoint(ctx,p->x,p->y);
 for(++p;p!=v.end();p++)CGContextAddLineToPoint(ctx,p->x,p->y);CGContextClosePath(ctx);CGContextFillPath(ctx);
}
void oval(double x,double y,double w,double ht,Col c,double a=1){fill(c,a);CGContextFillEllipseInRect(ctx,CGRectMake(x-w*.5,y-ht*.5,w,ht));}
void stroke(Col c,double w,double a=1){CGContextSetRGBStrokeColor(ctx,(c>>16)/255.,(c>>8&255)/255.,(c&255)/255.,a);CGContextSetLineWidth(ctx,w);}
void line(P p,P q,double w,Col c,double a=1){stroke(c,w,a);CGContextBeginPath(ctx);CGContextMoveToPoint(ctx,p.x,p.y);CGContextAddLineToPoint(ctx,q.x,q.y);CGContextStrokePath(ctx);}
void box(P p,P u,P v,double height,Col top,Col left,Col right){
 P a=p-u-v,b=p+u-v,c=p+u+v,d=p-u+v,z={0,-height};
 auto edge=[&](P x,P y,Col k){if(y.x<x.x)poly({x,y,y+z,x+z},k);};
 edge(a,b,left);edge(b,c,right);edge(c,d,left);edge(d,a,right);
 poly({a+z,b+z,c+z,d+z},top);
}

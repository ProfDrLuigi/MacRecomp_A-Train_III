static void car_model(int n,int group,P p,P u,P v){
 static const Col liveries[]={0x244eb3,0xd94725,0x646e79,0xe4b435,0x696d72,0x936441,0x2053ae};
 Col stripe=liveries[group],light=0xf5f2e7,edge=0x202c38;
 // One opaque hull underneath the individually antialiased panels.
 // Adjacent faces otherwise both leave the same subpixel seam translucent.
 auto solid=[&](P base,P a,P b,double height,Col colour){
  if(a.y<0)a=a*(-1.);
  P lift={0,-height};
  poly({base-a-b+lift,base+a-b+lift,base+a-b,base+a+b,base-a+b,base-a+b+lift},colour);
 };
 // Running gear and couplers
 box(p,u*.97,v*.81,1.35,0x384043,0x343b40,0x192331);
 for(int dir:{-1,1}){
  P pt=p+u*(.65*dir)+v*.81;oval(pt.x,pt.y-.48,1.76,1.23,0x16212a);oval(pt.x,pt.y-.48,.84,.6,0x697077);
 }
 p.y-=1.18;
 if(group>=4&&group<=5){
  solid(p,u,v,.72,0x555953);
  box(p,u,v,.72,0x9c9b8b,0x65665c,0x434942);
  for(int j=-7;j<=7;j++)line(p+u*(j/8.)-v+P{0,-.8},p+u*(j/8.)+v+P{0,-.8},.13,0x555953);
  // Paint the far pallet first, even on an ascending diagonal.
  // Leave the deck visible in the gap between the two loads.
  if(group==5)for(int order:{-1,1}){
   double sign=u.y<0?-order:order;
   auto base=p+u*(.50*sign)+P{0,-.78};auto a=u*.414,b=v*.82;
   solid(base,a,b,4.87,0x978776);
   box(base,a,b,4.87,0xfff5dc,0xcfbfa1,0x978776);
   for(double s:{-.65,.65}){
    P z=base+a*s;line(z-b+P{0,-4.9},z+b+P{0,-4.9},.36,0x8e8168);line(z+b+P{0,-4.9},z+b,.32,0x796c59);
   }
  }
 }else{
  solid(p,u,v,6.0,0x647080);
  box(p,u,v,5.62,0xdddace,light,0xb7bdbe);
  auto side=[&](P a,P b,bool end){
   auto pt=[&](double s,double z){return a+(b-a)*s+P{0,-z};};
   auto rect=[&](double l,double bottom,double r,double top,Col c){
    poly({pt(l,bottom),pt(r,bottom),pt(r,top),pt(l,top)},c);
   };
   rect(0,.35,1,1.9,stripe);rect(0,4.53,1,5.33,stripe);
   rect(0,.04,1,.29,0x656d79);
   if(end){
    rect(.055,1.78,.945,4.6,edge);
    for(double a:{.098,.524})rect(a,2.16,a+.374,4.33,0x305574);
    rect(.37,.04,.63,1.23,edge);
    for(double a:{.08,.78})rect(a,1.12,a+.13,1.62,group==6?0xffd184:0x9ca6a4);
   }else{
    int bays=group==6?6:9;
    for(int j=0;j<bays;j++){
     double a=.021+j*.96/bays,b=.021+(j+1)*.96/bays;
     if(j==1||j==bays-2){rect(a,.33,b,4.86,0x818b93);rect(a+.005,.41,b-.005,4.77,0xc0c6c5);}
     rect(a+.009,2,b-.009,4.46,0x192c43);rect(a+.016,2.21,b-.016,4.22,0x34678d);
     rect(a+.016,2.33,b-.016,2.78,0x5d89a6);
    }
    rect(.08,1.15,.88,1.38,0xf5ecdc);
   }
  };
  side(p-u+v,p+u+v,false);
  double s=u.y>=0?1:-1;side(p+u*s-v,p+u*s+v,true);
  box(p+P{0,-5.58},u,v,.42,0xe9e9df,0x939ea3,0x647080);
  box(p+P{0,-6.02},u*.93,v*.7,.19,0xf9f8ee,0xced0cb,0xa7adb3);
  for(double s:{-.45,.45}){
   auto pt=p+u*s+P{0,-6.25};
   box(pt,u*.138,v*.45,.45,0xaeb9c1,0x87919b,0x6a7281);
   for(int j=-1;j<=1;j++)line(pt+u*(.062*j)-v*.29+P{0,-.48},pt+u*(.062*j)+v*.29+P{0,-.48},.16,0x677483);
  }
  if(group==6&&(n==286||n==289)){
   auto cab=p+u*s;
   oval(cab.x,cab.y-1.6,6.6,2.4,0xf3efe4);
   oval(cab.x,cab.y-1.1,5.1,.79,0x234d9a);
  }
 }
}

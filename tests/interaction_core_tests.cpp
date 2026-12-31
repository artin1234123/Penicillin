#include "../interaction_core.h"
#include <cassert>
#include <iostream>
int main() {
  using namespace inkInteraction;
  assert(!laserExpired(2999,1000,false));
  assert(laserExpired(3000,1000,false));
  assert(!laserExpired(9000,1000,true));
  assert(!laserExpired(3000,2500,false));
  assert(!laserExpired(1499,1000,false,500));
  assert(laserExpired(1500,1000,false,500));
  assert(!laserExpired(30999,1000,false,30000));
  assert(laserExpired(31000,1000,false,30000));
  assert(!laserExpired(31000,1000,true,500));
  assert(angleDegrees({0,0},{10,0})==0);
  assert(angleDegrees({0,0},{0,-10})==90);
  assert(angleDegrees({0,0},{-10,0})==180);
  assert(angleDegrees({0,0},{0,10})==270);
  const auto snapped=snapLine({0,0},{100,3},true);
  assert(std::abs(snapped.y)<.001f);
  assert(std::abs(ink::distance({0,0},snapped)-std::hypot(100,3))<.001);
  ink::Stroke stroke{ink::Tool::Pencil,0xAACC3344,5,{{10,10},{40,90},{100,40}}};
  PenPause pause;
  pause.reset({100,40},1000);
  pause.move({102,41},3900);
  assert(!pause.ready(stroke,3999) && pause.ready(stroke,4000));
  pause.move({104,41},4000);
  assert(!pause.ready(stroke,6999) && pause.ready(stroke,7000));
  auto loop=stroke;
  loop.points.back()=loop.points.front();
  assert(!pause.ready(loop,7000));
  stroke.style.nib=ink::Nib::Flat;
  assert(straighten(stroke));
  assert(stroke.tool==ink::Tool::Line && stroke.points.size()==2);
  assert(stroke.points.front().x==10 && stroke.points.back().x==100);
  assert(stroke.color==0xAACC3344 && stroke.width==5);
  assert(ink::hasDefaultStyle(stroke));
  ink::Stroke dot{ink::Tool::Pencil,0xff000000,4,{{20,20}}};
  assert(!pause.ready(dot,9000) && !pause.ready(stroke,9000));
  assert(straighten(dot) && dot.points.size()==2);
  assert(!straighten(stroke));
  std::vector<ink::Stroke> scene{
    {ink::Tool::Line,0xff000000,3,{{45,15},{10,60}}},
    {ink::Tool::Circle,0xff000000,3,{{140,140},{60,60}}},
    {ink::Tool::Rectangle,0xff000000,3,{{170,10},{215,35}}},
    {ink::Tool::Arrow,0xff000000,3,{{-15,-15},{10,-20}}}
  };
  const ink::Point origin{10,60};
  auto match=magnetize({16,60},scene,6);
  assert(match.snapped && ink::distance(match.point,origin)==0);
  assert(!magnetize({16.1f,60},scene,6).snapped);
  assert(magnetize({9,-22},scene,5).point.y==-20);
  assert(magnetize({193,32},scene,5).point.y==35);
  assert(magnetize({138,100},scene,5,&origin).point.x==140);
  assert(!magnetize({100,100},scene,12,&origin).snapped);
  match=magnetize({103,64},scene,12,&origin);
  assert(match.snapped && ink::distance(match.point,{100,60})<.001);
  const ink::Point below{10,140};
  match=magnetize({97,141},scene,12,&below);
  assert(match.snapped && ink::distance(match.point,{100,140})<.001);
  const ink::Point inside{100,100};
  match=magnetize({103,64},scene,12,&inside);
  assert(match.snapped && std::abs(ink::distance(match.point,inside)-40)<.001);
  assert(match.point.x>100);
  std::cout<<"Idle laser, angle/snap and active-stroke straightening passed.\n";
}

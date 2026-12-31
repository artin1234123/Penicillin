#include "../tool_settings.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; std::exit(1); } } while (false)
int main() {
  inkSettings::Preferences prefs;
  CHECK(prefs.pen.width == 4 && prefs.highlighter.width == 16 && prefs.laser.width == 4);
  CHECK(prefs.line.width==4 && prefs.arrow.width==4 && prefs.line.opacity==1 && prefs.arrow.opacity==1);
  CHECK(inkSettings::laserIdleTimeoutMs == 2000);
  CHECK(!prefs.lineSnap && prefs.laserIdleSeconds==2 && inkSettings::laserIdleMilliseconds(prefs)==2000);
  CHECK(prefs.shape==inkSettings::Shape::Circle && prefs.shapes.width==4 && prefs.shapes.opacity==1);
  prefs.pen.pressure = true;
  prefs.pen.width = 7.25f;
  prefs.highlighter.opacity = .2f;
  prefs.laser.color = 0xFF123456;
  prefs.pen.style.nib=ink::Nib::Flat;
  prefs.pen.style.nibAngle=72.25f;
  prefs.line.width=3.75f;
  prefs.line.style.pattern=ink::LinePattern::Wave;
  prefs.arrow.opacity=.45f;
  prefs.arrow.style.pattern=ink::LinePattern::DashDotDot;
  prefs.arrow.style.start=ink::EndMarker::Circle;
  prefs.arrow.style.end=ink::EndMarker::ReverseTriangle;
  prefs.lineSnap=true; prefs.laserIdleSeconds=12.375f;
  prefs.shape=inkSettings::Shape::Graph;
  prefs.shapes.width=21.5f; prefs.shapes.opacity=.25f; prefs.shapes.style.pattern=ink::LinePattern::Dot;
  const auto original = inkSettings::serialize(prefs);
  inkSettings::Preferences restored;
  CHECK(inkSettings::parse(original, restored));
  CHECK(inkSettings::serialize(restored) == original);
  CHECK(original.find("BZTOOLS 3\n")==0);
  CHECK(restored.lineSnap && inkSettings::laserIdleMilliseconds(restored)==12375 && restored.shape==inkSettings::Shape::Graph);
  for(auto tool : {ink::Tool::Circle,ink::Tool::Square,ink::Tool::Rectangle})
    CHECK(&inkSettings::forTool(restored,tool)==&restored.shapes);
  const inkSettings::Preferences &constPrefs=restored;
  CHECK(&inkSettings::forTool(constPrefs,ink::Tool::Circle)==&restored.shapes);
  CHECK(&inkSettings::forTool(restored,ink::Tool::Polyline)==&restored.pen);
  CHECK(restored.shapes.width==21.5f && restored.shapes.opacity==.25f && restored.shapes.style.pattern==ink::LinePattern::Dot);
  CHECK(restored.pen.width==7.25f && restored.line.width==3.75f);
  CHECK(restored.pen.pressure && !restored.highlighter.pressure && !restored.laser.pressure);
  CHECK(inkSettings::forTool(restored, ink::Tool::Highlighter).opacity == .2f);
  CHECK(inkSettings::forTool(restored, ink::Tool::Line).width == 3.75f);
  CHECK(inkSettings::forTool(restored, ink::Tool::Arrow).style.end==ink::EndMarker::ReverseTriangle);
  CHECK(restored.pen.style.nib==ink::Nib::Flat && restored.pen.style.nibAngle==72.25f);
  CHECK(restored.line.style.pattern==ink::LinePattern::Wave && restored.arrow.style.start==ink::EndMarker::Circle);
  CHECK(inkSettings::withOpacity(0xFF123456, .2f) == 0x33123456);
  for (const auto &bad : {std::string(), std::string("BZTOOLS 2\n"), original + "junk",
                         std::string("BZTOOLS 1\n0 1 4294967295 0\n16 .35 4294967295 0\n4 1 4294967295 0\n"),
                         std::string("BZTOOLS 1\n4 nan 4294967295 0\n16 .35 4294967295 0\n4 1 4294967295 0\n"),
                         std::string("BZTOOLS 1\n4 1 4294967296 0\n16 .35 4294967295 0\n4 1 4294967295 0\n"),
                         std::string("BZTOOLS 1\n4 1 4294967295 0\n16 .35 4294967295 1\n4 1 4294967295 0\n"),
                         std::string(4097, ' ')}) {
    CHECK(!inkSettings::parse(bad, restored));
    CHECK(inkSettings::serialize(restored) == original);
  }
  const std::string legacy="BZTOOLS 1\n7.25 .8 4294901861 1\n19 .2 4294967295 0\n5 .9 4294901760 0\n";
  inkSettings::Preferences migrated;
  CHECK(inkSettings::parse(legacy,migrated));
  CHECK(migrated.pen.width==7.25f && migrated.pen.pressure && migrated.highlighter.width==19 && migrated.laser.width==5);
  CHECK(migrated.pen.style.nib==ink::Nib::Round && migrated.line.width==4 && migrated.arrow.width==4);
  CHECK(ink::hasDefaultStyle(migrated.line.style) && ink::hasDefaultStyle(migrated.arrow.style));
  CHECK(!migrated.lineSnap && migrated.laserIdleSeconds==2 && migrated.shape==inkSettings::Shape::Circle && migrated.shapes.width==4);
  // A v2 file preserves all five tool styles exactly and defaults only new fields.
  std::istringstream v3Input(original); std::string row; std::getline(v3Input,row);
  std::string version2="BZTOOLS 2\n";
  for(int i=0;i<5;++i) { CHECK(static_cast<bool>(std::getline(v3Input,row))); version2+=row+'\n'; }
  inkSettings::Preferences version2Restored;
  CHECK(inkSettings::parse(version2,version2Restored));
  auto expectedOld=prefs;
  expectedOld.shapes=inkSettings::Preferences{}.shapes; expectedOld.lineSnap=false;
  expectedOld.laserIdleSeconds=2; expectedOld.shape=inkSettings::Shape::Circle;
  CHECK(inkSettings::serialize(version2Restored)==inkSettings::serialize(expectedOld));
  const auto metadataStart=original.rfind('\n',original.size()-2)+1;
  const auto v3Rows=original.substr(0,metadataStart);
  for(const std::string tail : {"2 2 0\n","-1 2 0\n","0 .49 0\n","0 30.1 0\n",
                                "0 nan 0\n","0 inf 0\n","0 2 -1\n","0 2 4\n","0 2\n",""}) {
    CHECK(!inkSettings::parse(v3Rows+tail,restored));
    CHECK(inkSettings::serialize(restored)==original);
  }
  for(float seconds : {.5f, .501f, 2.f, 29.999f, 30.f}) {
    auto bounded=prefs; bounded.laserIdleSeconds=seconds;
    inkSettings::Preferences readback;
    CHECK(inkSettings::parse(inkSettings::serialize(bounded),readback));
    CHECK(readback.laserIdleSeconds==seconds);
    CHECK(inkSettings::laserIdleMilliseconds(readback)==static_cast<unsigned>(std::lround(seconds*1000)));
  }
  for(float seconds : {0.f, .49f, 30.1f, std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
    auto bad=prefs; bad.laserIdleSeconds=seconds;
    CHECK(inkSettings::serialize(bad).empty());
    CHECK(inkSettings::laserIdleMilliseconds(bad)==2000);
  }
  { auto bad=prefs; bad.shapes.pressure=true; CHECK(inkSettings::serialize(bad).empty()); }
  { auto bad=prefs; bad.shape=static_cast<inkSettings::Shape>(4); CHECK(inkSettings::serialize(bad).empty()); }
  const auto preserved=inkSettings::serialize(migrated);
  for(const std::string row : {"4 1 4294967295 0 7 0 0 0 45", "4 1 4294967295 0 -1 0 0 0 45",
       "4 1 4294967295 0 0 13 0 0 45", "4 1 4294967295 0 0 0 13 0 45",
       "4 1 4294967295 0 0 0 0 2 45", "4 1 4294967295 0 0 0 0 1 181",
       "4 1 4294967295 0 0 0 0 1 -1", "4 1 4294967295 0 0 0 0 1 nan"}) {
    const std::string defaultRow="4 1 4294967295 0 0 0 0 0 45\n";
    CHECK(!inkSettings::parse("BZTOOLS 2\n"+row+"\n"+defaultRow+defaultRow+defaultRow+defaultRow,migrated));
    CHECK(inkSettings::serialize(migrated)==preserved);
  }
  prefs.line.pressure=true; CHECK(inkSettings::serialize(prefs).empty()); prefs.line.pressure=false;
  prefs.arrow.style.end=static_cast<ink::EndMarker>(-1); CHECK(inkSettings::serialize(prefs).empty());
  prefs.arrow.style.end=ink::EndMarker::Default;
  prefs.pen.style.nibAngle=std::numeric_limits<float>::infinity(); CHECK(inkSettings::serialize(prefs).empty());
  prefs.pen.style.nibAngle=45;
  prefs.pen.opacity = std::numeric_limits<float>::infinity();
  CHECK(inkSettings::serialize(prefs).empty());
  std::cout << "Independent tool settings and strict persistence tests passed.\n";
}

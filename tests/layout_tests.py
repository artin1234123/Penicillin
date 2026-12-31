#!/usr/bin/env python3
"""Compile actual layout functions with a tiny portable shim and check geometry.

Requires Python 3 and a C++17 compiler (CXX environment variable or c++).
Does not load Windows APIs, launch the app, or alter release packages.
"""
from pathlib import Path
import os
import re
import shlex
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "main.cpp").read_text()

def function(name):
    match = re.search(r"static\s+(?:void|RECT|UINT)\s+" + name + r"\([^;]*?\)\s*\{", source)
    assert match, f"Missing layout function: {name}"
    start = match.start()
    opening = source.index("{", match.start())
    depth = 1
    i = opening + 1
    while depth:
        assert i < len(source), f"Unbalanced function: {name}"
        depth += (source[i] == "{") - (source[i] == "}")
        i += 1
    return source[start:i]

constants = "\n".join(re.findall(r"static const int (?:BW|STRIP_W)\s*=.*?;", source))
assert "BW" in constants and "STRIP_W" in constants
shim = r'''
#include <vector>
#include <string>
#include <iostream>
#include <cstdlib>
#include <algorithm>
using UINT=unsigned;
struct RECT { int left, top, right, bottom; };
struct Button { int id; RECT r; std::wstring label; };
static bool collapsed = false;
static std::vector<Button> buttons, slimButtons;
void require(bool condition, const char* message, int a=-1, int b=-1) {
  if (!condition) { std::cerr << message << " (ids " << a << ", " << b << ")\n"; std::exit(1); }
}
void verify(const std::vector<Button>& list, int width, int height) {
  for (std::size_t i=0;i<list.size();++i) {
    const auto& a=list[i];
    require(a.r.left>=0 && a.r.top>=0 && a.r.right<=width && a.r.bottom<=height,
            "Control outside client bounds",a.id);
    require(a.r.right>a.r.left && a.r.bottom>a.r.top,"Empty control",a.id);
    for (std::size_t j=0;j<i;++j) {
      const auto& b=list[j];
      require(a.id!=b.id,"Duplicate action ID",a.id,b.id);
      const bool intersects=a.r.left<b.r.right && b.r.left<a.r.right &&
                            a.r.top<b.r.bottom && b.r.top<a.r.bottom;
      require(!intersects,"Overlapping controls",a.id,b.id);
    }
  }
}
'''
main = r'''
int main() {
  Layout(); SlimLayout();
  require(!buttons.empty() && !slimButtons.empty(),"Empty layout");
  verify(buttons,BW,BH);
  verify(slimButtons,STRIP_W,STRIP_H);
  for(int id:{6,12,32,41,42,35,3}) {
    bool found=false;
    for(const auto& b:slimButtons) if(b.id==id) found=true;
    require(found,"Requested tool is missing from the primary toolbar",id);
  }
  int count=0, lastBottom=40;
  for(const auto& b:slimButtons) if(b.id<100 && b.id!=28) {
    require(b.r.left==9 && b.r.right==55,"Tool escaped the single vertical column",b.id);
    require(b.r.top>=lastBottom,"Single-column tool order overlaps",b.id);
    lastBottom=b.r.bottom; ++count;
  }
  require(count==17,"The 17 toolbar actions must stay in a single column");
  for(const auto& b:slimButtons) require(b.id!=40,"Plotting belongs in Shapes");
  for(int height:{480,600,720,768,1080,1440,2160}) for(UINT requested:{96u,120u,144u,192u,288u}) {
    const UINT dpi=FitToolbarDpiForHeight(requested,height);
    require(dpi>0 && dpi<=requested,"Invalid fitted toolbar scale");
    require((STRIP_H*dpi+48)/96<=static_cast<UINT>(height-24),"Single column exceeds work area");
  }
  collapsed=true;
  std::vector<Button> tab;
  for (auto b:slimButtons) if(b.id==28) { b.r=SlimRect(b); tab.push_back(b); }
  require(tab.size()==1,"Missing collapsed expand control");
  verify(tab,STRIP_W,TAB_H);
  require(tab[0].r.top>=40,"Collapsed expand control overlaps drag handle");
  for(const auto& b:slimButtons)
    require(b.r.top>=40,"Expanded control overlaps drag handle",b.id);
  // Physical rectangles and input mapping use the same MulDiv rounding.
  for (int dpi:{96,120,144,192,288,384}) {
    auto scale=[dpi](int n){return (n*dpi+48)/96;};
    auto unscale=[dpi](int n){return (n*96+dpi/2)/dpi;};
    auto verifyScaled=[&](const std::vector<Button>& list,int width,int height) {
      std::vector<Button> scaled;
      for(auto b:list) {
        const RECT r=b.r;
        b.r={scale(r.left),scale(r.top),scale(r.right),scale(r.bottom)};
        const int x=unscale((b.r.left+b.r.right)/2);
        const int y=unscale((b.r.top+b.r.bottom)/2);
        require(x>=r.left && x<r.right && y>=r.top && y<r.bottom,
                "Scaled button center misses input rectangle",b.id,dpi);
        scaled.push_back(b);
      }
      verify(scaled,scale(width),scale(height));
    };
    verifyScaled(buttons,BW,BH);
    verifyScaled(slimButtons,STRIP_W,STRIP_H);
    verifyScaled(tab,STRIP_W,TAB_H);
  }
  std::cout << "Layout geometry passed: " << buttons.size() << " panel controls, "
            << slimButtons.size() << " expanded strip controls, 1 collapsed control; 6 DPI scales.\n";
}
'''
with tempfile.TemporaryDirectory(prefix="bzink-layout-") as tmp:
    cpp = Path(tmp) / "layout_tests.cpp"
    binary = Path(tmp) / ("layout_tests.exe" if os.name == "nt" else "layout_tests")
    cpp.write_text(shim + constants + "\n" + function("Layout") + "\n" +
                   function("SlimLayout") + "\n" + function("SlimRect") + "\n" +
                   function("FitToolbarDpiForHeight") + main)
    cxx = os.environ.get("CXX", "c++")
    command = [cxx] if Path(cxx).is_file() else shlex.split(cxx)
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Werror"]
    if os.name == "nt":
        flags.append("-static")
    subprocess.run(command + flags + [str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

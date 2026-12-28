// Exercise the same slot transitions as the panel in an isolated configuration.
#include "../src/neural_slots.h"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
using namespace neuralslots;
int main() {
  if (!std::getenv("SPATIALHUB_TEST_EMPTY_HOME") || std::filesystem::exists(neuralown::configPath())) return 2;
  const std::string left="neural-re-detailer", right="official";
  assert((neuralmodel::Installed{true,true}.preferred()==left));
  assert((neuralmodel::Installed{false,true}.preferred()==right));
  assert((neuralmodel::Installed{false,false}.preferred()==left));
  std::string why;
  neuralown::Settings s;
  s.model=left; s.enabled=true; s.intensity=.70f; s.passes=2; s.pass2Intensity=.55f;
  s.style=1; s.gradeContrast=.25f; s.placement=1; s.modelResolution=.50f;
  s.compareModel=right;
  assert(neuralown::write("demo",s,&why));
  assert(select(false,"demo",right,s,neuralown::Settings{},&why));
  assert(s.model==right && s.enabled && s.placement==1 && s.compareModel.empty());
  s.intensity=1.25f; s.passes=3; s.modelResolution=.667f; s.pass2Intensity=1.6f;
  assert(neuralown::write("demo",s,&why));
  s=neuralown::read("demo");
  assert(select(false,"demo",left,s,neuralown::Settings{},&why));
  assert(s.enabled && s.model==left && s.passes==2 && s.intensity==.70f && s.pass2Intensity==.55f);
  assert(s.style==1 && s.gradeContrast==.25f && s.modelResolution==.50f);
  s.enabled=false;
  assert(select(false,"demo",right,s,neuralown::Settings{},&why));
  assert(!s.enabled && s.intensity==1.25f && s.passes==3 && s.pass2Intensity==1.6f && s.modelResolution==.667f);
  assert(!neuralown::read("").own);
  neuralviewer::Settings v;
  v.model=left;v.enabled=true;v.intensity=.90f;v.passes=2;v.passFeedback=.35f;
  v.modelResolution=.58f; v.passScale[1]=.5f; v.passIntensity[1]=1.1f;
  for(const std::string section:{"desktop","viewer:demo","video@screen-a"}) {
    const auto start=neuralviewer::starting(neuralviewer::Game);
    assert(select(true,section,right,v,start,&why));
    assert(v.intensity!=1.25f && v.enabled);
    v.intensity=.45f; v.passes=1;
    assert(neuralviewer::write(section,v,&why));
    v=neuralviewer::read(section);
    assert(select(true,section,left,v,start,&why));
    assert(v.enabled && v.intensity==.90f && v.passes==2 && v.passFeedback==.35f && v.modelResolution==.58f);
    assert(v.passScale[1]==.5f && v.passIntensity[1]==1.1f);
  }
  for (const std::string scope : {"video", "video@screen-b"}) {
    auto video = neuralviewer::starting(neuralviewer::Video);
    video.model = left;
    for (bool enabled : {true, false, true}) {
      video.reuseEdits = enabled;
      for (auto model : {right, left}) {
        assert(select(true, scope, model, video, neuralviewer::starting(neuralviewer::Video, !enabled), &why));
        assert(video.model == model && video.reuseEdits == enabled);
      }
    }
  }
  assert(bank(true,"a:b",left)!=bank(true,"a_b",left));
  assert(bank(false,"demo","../test").find("..")==std::string::npos);
  std::cout<<"Model preference and independent presets OK\n";
}

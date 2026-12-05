#include "app/background_job.h"
#include "app/converter.h"
#include "app/file_dialog.h"
#include "app/taiko_tuning.h"
#include "app/preview_route.h"
#include <raylib.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>

namespace {
using namespace locus::converter;
using namespace locus::core;
namespace fs=std::filesystem;

constexpr Color background{17,20,27,255}, panel{26,31,42,255}, raised{40,47,63,255};
constexpr Color ink{237,241,250,255}, quiet{165,176,195,255}, accent{96,225,182,255};
constexpr Color caution{255,175,149,255};
constexpr float margin=20;

// One scalable font atlas for the entire desktop. Load the packaged OFL
// face relative to the executable, independently of the working directory.
Font uiFont{};

void LoadUiFont() {
    uiFont=GetFontDefault();
    const auto path=fs::u8path(GetApplicationDirectory())/"ui-fonts"/"NotoSans-Regular.ttf";
    std::ifstream input(path,std::ios::binary);
    if (!input) return;
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)),
                                           std::istreambuf_iterator<char>());
    if (bytes.empty() || bytes.size()>16*1024*1024) return;
    std::vector<int> glyphs;
    const auto add=[&](int first,int last) {
        for (int c=first;c<=last;++c) glyphs.push_back(c);
    };
    add(0x20,0x17f);   // Basic and extended Latin
    add(0x370,0x52f);  // Greek and Cyrillic
    add(0x2000,0x206f); // Common punctuation
    add(0x20a0,0x20cf);
    const auto font=LoadFontFromMemory(".ttf",bytes.data(),static_cast<int>(bytes.size()),
                                      48,glyphs.data(),static_cast<int>(glyphs.size()));
    if (font.texture.id!=0 && font.texture.id!=GetFontDefault().texture.id) {
        uiFont=font;
        SetTextureFilter(uiFont.texture,TEXTURE_FILTER_BILINEAR);
    }
}

void Text(const std::string& text,float x,float y,int size=18,Color color=ink) {
    DrawTextEx(uiFont,text.c_str(),{x,y},static_cast<float>(size),1.0f,color);
}
bool Hover(Rectangle rect) { return CheckCollisionPointRec(GetMousePosition(),rect); }
bool Click(Rectangle rect) { return Hover(rect) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }
bool Button(Rectangle rect,const std::string& label,bool enabled=true,bool active=false) {
    DrawRectangleRec(rect,active && enabled ? accent : enabled && Hover(rect) ? Color{56,68,88,255} : raised);
    const int size=17;
    const auto extent=MeasureTextEx(uiFont,label.c_str(),static_cast<float>(size),1.0f);
    Text(label,rect.x+(rect.width-extent.x)/2,rect.y+(rect.height-extent.y)/2,size,
         active && enabled ? background : enabled ? ink : quiet);
    return enabled && Click(rect);
}
void Clip(Rectangle r) {
    BeginScissorMode(static_cast<int>(r.x),static_cast<int>(r.y),
                     static_cast<int>(r.width),static_cast<int>(r.height));
}
float Unit(float value) { return std::clamp(value,0.0f,1.0f); }
void Slider(Rectangle area,float ratio) {
    const auto middle=area.y+area.height/2;
    DrawRectangleRec({area.x,middle-2,area.width,4},raised);
    DrawRectangleRec({area.x,middle-2,area.width*Unit(ratio),4},accent);
    DrawCircleV({area.x+area.width*Unit(ratio),middle},6,accent);
}
std::string Decimal(double value,int precision=2) {
    std::ostringstream s;
    s<<std::fixed<<std::setprecision(precision)<<value;
    return s.str();
}
Selection Selected(const std::vector<bool>& values) {
    Selection result;
    for (std::size_t i=0;i<values.size();++i) if (values[i]) result.push_back(i);
    return result;
}

struct Outcome {
    std::shared_ptr<SourceSet> source;
    std::shared_ptr<GeneratedSet> generated;
    std::string message;
    std::optional<BatchResult> batch;
    bool ok=false;
};

class Desktop {
public:
    Desktop()=default;
    ~Desktop() { CloseTrack(); }
    void OpenPath(const fs::path& path) {
        if (path.empty() || job_.Busy()) return;
        job_.Start("Reading source",[path](auto& state) {
            Outcome out;
            out.source=Open(path,out.message,&state.cancel);
            out.ok=bool(out.source);
            if (out.ok) out.message="Source loaded";
            return out;
        });
    }
    void Frame() {
        try {
            if (auto out=job_.Poll()) Apply(std::move(*out));
            if (!job_.Busy() && IsFileDropped()) {
                const auto files=LoadDroppedFiles();
                std::vector<fs::path> paths;
                for (unsigned i=0;i<files.count;++i) {
                    auto path=fs::u8path(files.paths[i]);
                    auto ext=path.extension().u8string();
                    for (auto& ch:ext) if (ch>='A' && ch<='Z') ch=static_cast<char>(ch-'A'+'a');
                    if (ext==".osu" || ext==".osz") paths.push_back(std::move(path));
                }
                if (paths.size()==1 && !batchMode_) OpenPath(paths.front());
                else if (!paths.empty()) QueueBatch(std::move(paths));
                UnloadDroppedFiles(files);
            }
            if (track_.ctxData && playing_) UpdateMusicStream(track_);
            const float width=static_cast<float>(GetScreenWidth()),height=static_cast<float>(GetScreenHeight());
            BeginDrawing();
            ClearBackground(background);
            Header(width);
            const float left=std::clamp(width*.28f,270.0f,390.0f);
            const Rectangle sources{margin,135,left,height-190};
            const Rectangle main{sources.x+sources.width+margin,135,width-left-3*margin,height-190};
            if (batchMode_) BatchPanel(sources);
            else Sources(sources);
            if (settings_) Settings(main);
            else Preview(main);
            const auto state=job_.Busy() ? job_.Status() : status_;
            Text(state,margin,height-36,18,error_ && !job_.Busy() ? caution : quiet);
            EndDrawing();
        } catch (const std::exception& e) {
            status_=e.what();
            error_=true;
        }
    }
private:
    void CloseTrack() {
        if (track_.ctxData) UnloadMusicStream(track_);
        track_={};
        playing_=false;
        time_=0;
    }
    void Apply(Outcome out) {
        status_=std::move(out.message);
        error_=!out.ok;
        if (out.batch) {
            batchResult_=std::move(*out.batch);
            batchMode_=true;
            return;
        }
        if (out.source) {
            CloseTrack();
            source_=std::move(out.source);
            sourceSelection_.assign(source_->maps.size(),true);
            generated_.reset();
            route_={};
            sourceScroll_=0;
            settings_=true;
        } else if (out.generated) {
            CloseTrack();
            generated_=std::move(out.generated);
            exportSelection_.assign(generated_->charts.size(),true);
            outputScroll_=0;
            SelectPreview(0);
            if (IsAudioDeviceReady()) {
                const auto extension=fs::u8path(generated_->manifest.audioFile).extension().u8string();
                const auto& audio=generated_->audio;
                track_=LoadMusicStreamFromMemory(extension.c_str(),
                    reinterpret_cast<const unsigned char*>(audio.data()),static_cast<int>(audio.size()));
                track_.looping=false;
            }
            settings_=false;
        }
    }
    void QueueBatch(std::vector<fs::path> paths) {
        if (job_.Busy()) return;
        for (auto& path:paths) if (std::find(batchSources_.begin(),batchSources_.end(),path)==batchSources_.end())
            batchSources_.push_back(std::move(path));
        batchMode_=true;settings_=true;batchResult_.reset();batchScroll_=0;
        status_="Choose Batch export to convert all queued sources";
        error_=false;
    }
    void OpenSources(bool batch) {
#ifdef _WIN32
        auto paths=ChooseSources();
        if (paths.empty()) return;
        if (!batch && paths.size()==1) {batchMode_=false;OpenPath(paths.front());}
        else QueueBatch(std::move(paths));
#else
        batchMode_=batch;
        OpenFileDialog(FileDialog::Source);
#endif
    }
    void StartBatch(const fs::path& directory) {
        if (batchSources_.empty() || job_.Busy() || directory.empty()) return;
        const auto sources=batchSources_;
        const auto options=options_;
        batchResult_.reset();
        job_.Start("Preparing batch",[sources,options,directory](auto& state) {
            Outcome out;
            auto batch=ConvertBatch(sources,directory,options,&state.cancel,
                [&state](const std::string& phase){state.Report(phase);});
            const auto done=batch.Succeeded();
            out.message=batch.error.empty() ?
                std::to_string(done)+"/"+std::to_string(sources.size())+" packs exported"+
                (batch.cancelled?" (canceled)":"") : batch.error;
            out.ok=done==sources.size() && !batch.cancelled && batch.error.empty();
            out.batch=std::move(batch);
            return out;
        });
    }
    void BatchPanel(Rectangle box) {
        DrawRectangleRec(box,panel);
        Text("Batch queue",box.x+14,box.y+13,20);
        if (Button({box.x+14,box.y+48,80,34},"Add",!job_.Busy())) OpenSources(true);
        if (Button({box.x+102,box.y+48,80,34},"Clear",!job_.Busy())) {
            batchSources_.clear();batchResult_.reset();batchScroll_=0;
        }
        Text(std::to_string(batchSources_.size())+" sources / all difficulties",box.x+14,box.y+94,16,quiet);
        if (batchSources_.empty()) Text("Add or drop OSU/OSZ files.",box.x+14,box.y+119,16,quiet);
        const Rectangle list{box.x+9,box.y+145,box.width-18,box.height-155};
        if (Hover(list)) batchScroll_=std::clamp(batchScroll_-GetMouseWheelMove()*45.0f,0.0f,
            std::max(0.0f,batchSources_.size()*56.0f-list.height));
        Clip(list);
        for (std::size_t i=0;i<batchSources_.size();++i) {
            const Rectangle row{list.x,list.y+i*56-batchScroll_,list.width,53};
            if (row.y+row.height<list.y || row.y>list.y+list.height) continue;
            DrawRectangleRec(row,raised);
            Text(batchSources_[i].filename().u8string(),row.x+8,row.y+5,16);
            const BatchItem* item=batchResult_ && i<batchResult_->items.size()?&batchResult_->items[i]:nullptr;
            if (item) Text(item->output.empty()?item->error:"Exported: "+item->output.filename().u8string(),
                row.x+8,row.y+29,14,item->output.empty()?caution:accent);
            else Text("Queued",row.x+8,row.y+29,14,quiet);
        }
        EndScissorMode();
    }
    void StartGenerate() {
        auto source=source_;
        const auto selection=Selected(sourceSelection_);
        const auto options=options_;
        job_.Start("Preparing generation",[source,selection,options](auto& state) {
            Outcome out;
            out.generated=Generate(*source,selection,options,out.message,&state.cancel,
                [&state](const std::string& phase){ state.Report(phase); });
            out.ok=bool(out.generated);
            if (out.ok) out.message="Generation finished";
            return out;
        });
    }
    void OpenFileDialog(FileDialog type) {
        const auto suggested=type==FileDialog::Pack && generated_ ?
            SuggestedPackFilename(*generated_,Selected(exportSelection_)) : std::string{};
        const auto path=ChooseFile(type,fs::u8path(suggested));
        if (!path.empty()) HandlePath(type,path);
#ifndef _WIN32
        else {
            pathDialog_=type;
            pathField_=suggested;
        }
#endif
    }
    void HandlePath(FileDialog type,const fs::path& path) {
        if (type==FileDialog::Directory) { StartBatch(path);return; }
        if (type==FileDialog::Source) {
            if (batchMode_) QueueBatch({path});else OpenPath(path);
            return;
        }
        if (type==FileDialog::Pack) {
            const auto set=generated_;
            const auto selection=Selected(exportSelection_);
            job_.Start("Exporting selected difficulties",[set,path,selection](auto& state) {
                Outcome out;
                out.ok=Export(*set,selection,path,out.message,&state.cancel);
                if (out.ok) out.message="Exported "+path.filename().u8string();
                return out;
            });
            return;
        }
        error_=!(type==FileDialog::LoadPreset ? LoadPreset(path,options_,status_) : SavePreset(path,options_,status_));
        if (!error_) status_=type==FileDialog::LoadPreset ? "Preset loaded" : "Preset saved";
    }
    void Header(float width) {
        Text("LOCUS CONVERTER",margin,24,28);
        Text("osu!taiko  /  LOCUS Pack",width-265,32,18,quiet);
        if (pathDialog_) {
            for (int c; (c=GetCharPressed())!=0;) {
                int count=0;
                const char* utf8=CodepointToUTF8(c,&count);
                pathField_.append(utf8,static_cast<std::size_t>(count));
            }
            if (IsKeyPressed(KEY_BACKSPACE) && !pathField_.empty()) {
                auto from=pathField_.size()-1;
                while (from && (static_cast<unsigned char>(pathField_[from])&0xc0)==0x80) --from;
                pathField_.resize(from);
            }
            DrawRectangleRec({margin,75,width-2*margin,38},raised);
            Text(pathField_.empty() ? "File path" : pathField_,margin+10,86);
            if (IsKeyPressed(KEY_ESCAPE)) pathDialog_.reset();
            if (pathDialog_ && IsKeyPressed(KEY_ENTER) && !pathField_.empty()) {
                const auto type=*pathDialog_;
                pathDialog_.reset();
                HandlePath(type,fs::u8path(pathField_));
            }
            return;
        }
        const bool available=!job_.Busy();
        if (Button({margin,76,82,36},"Open",available)) OpenSources(false);
        if (Button({margin+90,76,82,36},"Batch",available,batchMode_)) {
            batchMode_=!batchMode_;settings_=true;
            if (batchMode_ && batchSources_.empty()) OpenSources(true);
        }
        if (batchMode_) {
            if (Button({margin+180,76,188,36},"Batch export",available && !batchSources_.empty(),true)) {
#ifdef _WIN32
                const auto directory=ChooseDirectory();
                if (!directory.empty()) StartBatch(directory);
#else
                pathDialog_=FileDialog::Directory;pathField_.clear();
#endif
            }
        } else {
        if (Button({margin+180,76,105,36},"Generate",available && source_ &&
            std::any_of(sourceSelection_.begin(),sourceSelection_.end(),[](bool selected){return selected;}),true))
            StartGenerate();
        if (Button({margin+293,76,120,36},"Export pack",available && generated_ &&
            std::any_of(exportSelection_.begin(),exportSelection_.end(),[](bool selected){return selected;})))
            OpenFileDialog(FileDialog::Pack);
        }
        if (job_.Busy() && Button({margin+422,76,105,36},"Cancel")) {
            job_.Cancel();
            status_="Cancel requested";
        }
        if (Button({width-258,76,116,36},"Parameters",true,settings_)) { settings_=true; }
        if (Button({width-132,76,112,36},"Preview",!batchMode_,!settings_)) { settings_=false; editing_=-1; }
    }
    void Sources(Rectangle box) {
        DrawRectangleRec(box,panel);
        const bool outputs=generated_ && !settings_;
        Text(outputs?"Generated difficulties":"Source difficulties",box.x+14,box.y+13,20);
        if (!source_) {
            Text("Open or drop an OSU or OSZ file.",box.x+14,box.y+56,16,quiet);
            return;
        }
        const auto& first=source_->maps.front();
        auto& selection=outputs ? exportSelection_ : sourceSelection_;
        if (Button({box.x+14,box.y+48,80,34},"All",!job_.Busy()))
            std::fill(selection.begin(),selection.end(),true);
        if (Button({box.x+102,box.y+48,80,34},"None",!job_.Busy()))
            std::fill(selection.begin(),selection.end(),false);
        Clip({box.x,box.y+86,box.width,78});
        Text(first.songTitle,box.x+14,box.y+93,18);
        Text(first.artist,box.x+14,box.y+117,16,quiet);
        Text(Decimal(60000.0/first.timing.front().beatMs,1)+" BPM  |  "+
             std::to_string(first.timing.size())+" tempo markers",box.x+14,box.y+140,15,quiet);
        EndScissorMode();
        const Rectangle list{box.x+9,box.y+175,box.width-18,box.height-185};
        auto& scroll=outputs ? outputScroll_ : sourceScroll_;
        if (Hover(list)) scroll=std::clamp(scroll-GetMouseWheelMove()*45.0f,0.0f,
            std::max(0.0f,selection.size()*36.0f-list.height));
        Clip(list);
        for (std::size_t i=0;i<selection.size();++i) {
            const Rectangle row{list.x,list.y+i*36-scroll,list.width,33};
            if (row.y+row.height<list.y || row.y>list.y+list.height) continue;
            DrawRectangleRec(row,outputs && i==preview_?raised:panel);
            const Rectangle check{row.x+8,row.y+7,20,20};
            DrawRectangleRec(check,selection[i]?accent:raised);
            if (selection[i]) Text("+",check.x+4,check.y+1,19,background);
            const auto& label=outputs?generated_->charts[i].title:source_->maps[i].title;
            Text(label,row.x+40,row.y+7,17);
            if (!Hover(list) || job_.Busy()) continue;
            if (Click(check) || (!outputs && Click(row))) selection[i]=!selection[i];
            else if (outputs && Click(row)) SelectPreview(i);
        }
        EndScissorMode();
    }
    void Settings(Rectangle box) {
        using namespace locus::app;
        DrawRectangleRec(box,panel);
        const auto x=box.x+15,y=box.y+13;
        const bool enabled=!job_.Busy() && !pathDialog_;
        const char* styles[]={"Musical","Flow","Classic"};
        if (Button({x,y,104,34},styles[static_cast<int>(options_.style)],enabled)) {
            options_.style=static_cast<TaikoStyle>((static_cast<int>(options_.style)+1)%3);
            editing_=-1;
            weightScroll_=0;
        }
        if (Button({x+113,y,108,34},options_.grid==TaikoGrid::Automatic?"Auto grid":"Half speed",enabled))
            options_.grid=options_.grid==TaikoGrid::Automatic?TaikoGrid::HalfSpeed:TaikoGrid::Automatic;
        if (Button({x+230,y,136,34},options_.variation==TaikoVariation::Transform?"Rotate / mirror":"Literal repeats",
            enabled && options_.style!=TaikoStyle::Classic))
            options_.variation=options_.variation==TaikoVariation::Transform?TaikoVariation::Literal:TaikoVariation::Transform;
        if (Button({x,y+45,105,34},"Load preset",enabled)) OpenFileDialog(FileDialog::LoadPreset);
        if (Button({x+114,y+45,106,34},"Save preset",enabled)) OpenFileDialog(FileDialog::SavePreset);
        if (Button({x+229,y+45,106,34},"Reset",enabled)) { options_={}; editing_=-1; }
        const Rectangle area{x,box.y+108,box.width-30,box.height-119};
        if (options_.style==TaikoStyle::Classic) {
            Text("Classic cycle - 180-degree reversals forbidden.",area.x,area.y,17,quiet);
            return;
        }
        int count=0;
        for (int i=0;i<TaikoWeights::count;++i) if (HasTaikoControl(options_.style,i)) ++count;
        if (Hover(area)) weightScroll_=std::clamp(weightScroll_-GetMouseWheelMove()*48.0f,0.0f,
                                                      std::max(0.0f,count*37.0f-area.height));
        if (enabled && editing_>=0) {
            while (const int code=GetCharPressed())
                if (editValue_.size()<30 && code<128 &&
                    std::string("0123456789.,-+Ee").find(static_cast<char>(code))!=std::string::npos)
                    editValue_.push_back(static_cast<char>(code));
            if ((IsKeyPressed(KEY_BACKSPACE)||IsKeyPressedRepeat(KEY_BACKSPACE)) && !editValue_.empty())
                editValue_.pop_back();
            if (IsKeyPressed(KEY_ENTER)) {
                if (auto value=ParseTaikoValue(editValue_)) {
                    options_.weights.Set(kTaikoControls[editing_].key,*value);
                    editing_=-1;
                }
            }
            if (IsKeyPressed(KEY_ESCAPE)) editing_=-1;
        }
        Clip(area);
        float row=area.y-weightScroll_;
        for (int i=0;i<TaikoWeights::count;++i) {
            if (!HasTaikoControl(options_.style,i)) continue;
            const auto& control=kTaikoControls[i];
            const auto slider=Rectangle{area.x+std::min(area.width*.50f,335.0f),row+3,
                area.width-std::min(area.width*.50f,335.0f)-96,29};
            const auto field=Rectangle{area.x+area.width-84,row+3,80,29};
            const auto value=options_.weights.Value(control.key);
            const auto highest=TaikoSliderMax(control.key);
            Text(control.label,area.x,row+9,16);
            Slider(slider,static_cast<float>(TaikoSliderPosition(control.key,value))/highest);
            DrawRectangleRec(field,raised);
            const auto valid=editing_!=i || ParseTaikoValue(editValue_).has_value();
            Text(editing_==i ? editValue_:FormatTaikoValue(value),field.x+5,row+9,15,valid?ink:caution);
            if (enabled && Hover(area) && Click(field)) { editing_=i; editValue_.clear(); }
            if (enabled && Hover(area) && Click(slider)) { draggingWeight_=i; editing_=-1; }
            if (enabled && draggingWeight_==i && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                const auto ratio=Unit((GetMouseX()-slider.x)/slider.width);
                options_.weights.Set(control.key,std::round(ratio*highest)/kTaikoSliderScale);
            }
            row+=37;
        }
        EndScissorMode();
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) draggingWeight_=-1;
    }
    void SelectPreview(std::size_t i) {
        preview_=i;
        const auto& chart=generated_->charts[i];
        route_.Compile(chart.route,chart.offsetSeconds);
    }
    void Preview(Rectangle box) {
        DrawRectangleRec(box,panel);
        if (!generated_) {
            Text("Generate a difficulty to preview its route.",box.x+14,box.y+17,18,quiet);
            return;
        }
        const auto& chart=generated_->charts[preview_];
        const auto& ratings=generated_->ratings[preview_];
        Text(chart.title,box.x+14,box.y+15,22);
        Text(Decimal(ratings.overall)+" stars  |  "+std::to_string(ratings.notes)+
            " notes  |  "+Decimal(ratings.keysPerSecondPeak,1)+" peak keys/s",
            box.x+14,box.y+46,17,quiet);
        const Rectangle canvas{box.x+14,box.y+83,box.width-28,box.height-168};
        DrawRectangleRec(canvas,background);
        const auto duration=track_.ctxData ? GetMusicTimeLength(track_) :
            static_cast<float>(std::max(0.0,route_.EndSeconds()));
        if (track_.ctxData && playing_ && IsMusicStreamPlaying(track_) && !seekDragging_)
            time_=GetMusicTimePlayed(track_);
        const Rectangle timeline{box.x+117,box.y+box.height-54,box.width-223,33};
        if (Click(timeline)) seekDragging_=true;
        if (seekDragging_ && duration>0) {
            time_=duration*Unit((GetMouseX()-timeline.x)/timeline.width);
            if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                if (track_.ctxData) SeekMusicStream(track_,time_);
                seekDragging_=false;
            }
        }
        if (Button({box.x+14,timeline.y,92,34},playing_?"Pause":"Play",track_.ctxData!=nullptr)) {
            if (playing_) PauseMusicStream(track_);
            else if (IsMusicStreamPlaying(track_)) ResumeMusicStream(track_);
            else {
                PlayMusicStream(track_);
                SeekMusicStream(track_,time_>=duration-.03f?0:time_);
            }
            playing_=!playing_;
        }
        if (playing_ && track_.ctxData && !IsMusicStreamPlaying(track_)) playing_=false;
        Slider(timeline,duration>0?time_/duration:0);
        Text(Decimal(time_,1)+" s",timeline.x+timeline.width+11,timeline.y+9,17,quiet);
        if (!route_.Ready()) return;
        const auto center=route_.PositionAt(time_);
        const auto scale=std::min(canvas.width,canvas.height)/
            static_cast<float>(std::max(1.0,route_.UnitsPerSecond()*4.25));
        const auto project=[&](GridPoint point) {
            return Vector2{canvas.x+canvas.width*.5f+static_cast<float>(point.x-center.x)*scale,
                canvas.y+canvas.height*.5f+static_cast<float>(point.y-center.y)*scale};
        };
        PreparePreviewSpans(route_,time_,spans_);
        Clip(canvas);
        for (const auto& span:spans_) {
            DrawLineEx(project(span.from),project(span.to),3,accent);
            DrawCircleV(project(span.to),3,ink);
        }
        DrawCircleV(project(center),7,accent);
        EndScissorMode();
    }

    std::shared_ptr<SourceSet> source_;
    std::shared_ptr<GeneratedSet> generated_;
    BackgroundJob<Outcome> job_;
    TaikoOptions options_;
    TimedRoute route_;
    std::vector<TimedRouteSpan> spans_;
    std::vector<bool> sourceSelection_,exportSelection_;
    std::vector<fs::path> batchSources_;
    std::optional<BatchResult> batchResult_;
    float batchScroll_=0;
    bool batchMode_=false;
    std::optional<FileDialog> pathDialog_;
    Music track_{};
    std::string status_="Open an osu! source to begin",editValue_,pathField_;
    std::size_t preview_=0;
    float time_=0,sourceScroll_=0,outputScroll_=0,weightScroll_=0;
    int editing_=-1,draggingWeight_=-1;
    bool settings_=true,error_=false,playing_=false,seekDragging_=false;
};
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1152,760,"LOCUS Converter");
    SetWindowMinSize(850,600);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    LoadUiFont();
    InitAudioDevice();
    {
        Desktop desktop;
        while (!WindowShouldClose()) desktop.Frame();
    }
    if (IsAudioDeviceReady()) CloseAudioDevice();
    if (uiFont.texture.id!=0 && uiFont.texture.id!=GetFontDefault().texture.id)
        UnloadFont(uiFont);
    CloseWindow();
    return 0;
}

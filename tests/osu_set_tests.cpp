#include <algorithm>
#include "app/converter.h"
#include "app/background_job.h"
#include "app/package_validation.h"
#include "app/song_archive.h"
#include "core/timed_route.h"
#include "core/utf8.h"
#include "app/taiko_audio.h"
#include "app/editor_waveform.h"
#include "app/pcm_decoder.h"
#include "app/taiko_spectrum_analyzer.h"
#include "core/taiko_audio_context.h"

#include "app/local_identity.h"
#include "song_fixture.h"
#include <miniz.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <thread>

namespace fs=std::filesystem;
using namespace locus::app;
using namespace locus::core;
void Check(bool ok,const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}
struct Temp {
    fs::path path=fs::temp_directory_path()/("locus-osz-"+NewLocalId());
    Temp() {fs::create_directories(path);}
    ~Temp(){std::error_code ec;fs::remove_all(path,ec);}
};
std::string Map(const std::string& name,int mode=1,const std::string& background="bg.png") {
    return "osu file format v14\n[General]\nAudioFilename: song.wav\nPreviewTime: 250\nMode:"+
        std::to_string(mode)+"\n[Metadata]\nTitle: Song\nTitleUnicode: 曲\nArtist: Artist\nCreator: Mapper\n"
        "Tags: test tag\nVersion:"+name+"\n[Events]\n0,0,\""+background+"\",0,0\n"
        "[TimingPoints]\n0,500,4,2,0,100,1,0\n2000,400,4,2,0,100,1,0\n"
        "[HitObjects]\n0,0,500,1,0\n0,0,750,1,0\n0,0,2000,1,0\n0,0,2200,8,0,2500\n";
}
void Archive(const fs::path& path,const std::string& audio,bool includeAudio,
             const std::string& background="bg.png",bool includeSibling=true,bool extendedSibling=false) {
    mz_zip_archive zip{};
    Check(mz_zip_writer_init_heap(&zip,0,0)!=0,"init ZIP");
    const auto add=[&](const char* name,const std::string& data) {
        Check(mz_zip_writer_add_mem(&zip,name,data.data(),data.size(),MZ_BEST_COMPRESSION)!=0,"add ZIP entry");
    };
    if (includeSibling)
        add("a.osu",Map("Easy",1,background)+(extendedSibling ? "0,0,2400,1,4\n0,0,2600,1,0\n" : ""));
    add("b.osu",Map("Hard",1,background));
    add("other.osu",Map("Standard",0,background));
    if (includeAudio) add("song.wav",audio);
    const unsigned char png[]={
        0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,
        0,0,0,13,0x49,0x48,0x44,0x52,0,0,0,1,0,0,0,1,8,4,0,0,0,0xb5,0x1c,0x0c,0x02,
        0,0,0,11,0x49,0x44,0x41,0x54,0x78,0xda,0x63,0x64,0xf8,0x0f,0,1,5,1,1,0x27,0x18,0xe3,0x66,
        0,0,0,0,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82};
    add(background.c_str(),std::string(reinterpret_cast<const char*>(png),sizeof(png)));
    void* bytes=nullptr;
    size_t size=0;
    Check(mz_zip_writer_finalize_heap_archive(&zip,&bytes,&size)!=0,"finish ZIP");
    std::ofstream out(path,std::ios::binary);
    out.write(static_cast<const char*>(bytes),static_cast<std::streamsize>(size));
    out.close();
    mz_free(bytes);
    mz_zip_writer_end(&zip);
    Check(static_cast<bool>(out),"write ZIP");
}
void SpectrumAnalysis() {
    // Equal-and-opposite channels must not cancel the spectrum.
    const auto generate=[](unsigned rate,bool change,bool silent) {
        TaikoSpectrumAnalyzer analyzer(rate,2);
        std::vector<TaikoSpectrumFrame> frames;
        for (unsigned i=0;i<rate*2;++i) {
            const double hz=change && i>=rate ? 3200 : 160;
            const float a=silent ? 0.f : .7f*std::sin(2*3.14159265358979323846*hz*i/rate);
            const float pcm[]={a,-a};
            analyzer.Push(pcm,frames);
        }
        analyzer.Finish(frames);
        return frames;
    };
    for (unsigned rate:{8000u,44100u,48000u}) {
        const auto stable=generate(rate,false,false), changed=generate(rate,true,false),
                   silent=generate(rate,false,true);
        Check(stable.size()==50 && changed.size()==50 && silent.size()==50,"spectrum time bins");
        Check(stable[20].bands[1]>180 && stable[20].level>50,"bass spectrum");
        Check(changed[40].bands[4]>200 && changed[40].level>50,"treble spectrum");
        const auto a=DescribeTaikoTexture(stable,0,1999);
        const auto b=DescribeTaikoTexture(changed,0,1999);
        const auto quiet=DescribeTaikoTexture(silent,0,1999);
        Check(a.bass>b.bass && b.motion>a.motion && b.activity>a.activity,"texture change");
        Check(quiet.confidence==0 && quiet.motion==0 && quiet.activity==0,"silence");
        Check(DescribeTaikoTexture(stable,3000,4000).confidence==0,"no extrapolation");
    }
    TaikoSpectrumAnalyzer partial(44100,1);
    std::vector<TaikoSpectrumFrame> frames;
    float zero=0;
    partial.Push(&zero,frames);
    partial.Finish(frames);
    partial.Finish(frames);
    Check(frames.size()==1,"final partial spectrum");
}

void AudioRecurrence() {
    constexpr unsigned rate=48000;
    TaikoSpectrumAnalyzer analyzer(rate,2);
    std::vector<TaikoSpectrumFrame> frames;
    // Equal spectral bands, different melodies. Repeat A at half amplitude.
    const double a[]={440,523.251,659.255,587.33}, b[]={493.883,554.365,698.456,622.254};
    for (unsigned i=0;i<rate*6;++i) {
        const auto part=i/(rate*6/5),cell=(i/(rate*3/10))%4;
        const double hz=part==1 ? b[cell] : part>=3 ? 440 : a[cell];
        const float v=(part==2 ? .35f : .7f)*std::sin(6.283185307179586*hz*i/rate);
        const float pcm[]={v,-v};
        analyzer.Push(pcm,frames);
    }
    analyzer.Finish(frames);
    using namespace locus::core::taiko;
    const auto first=DescribeAudioContext(frames,600,600);
    const auto other=DescribeAudioContext(frames,1800,600);
    const auto repeated=DescribeAudioContext(frames,3000,600);
    const auto steady=DescribeAudioContext(frames,4800,600);
    Check(first.confidence>.3 && repeated.confidence>.3 && steady.confidence<.05,
          "context confidence");
    Check(std::max_element(frames[4].chroma.begin(),frames[4].chroma.end())-
          frames[4].chroma.begin()==9,"A pitch class");
    AudioContextIndex index;
    index.Remember(first,600,600,0);
    index.Remember(other,1800,600,1);
    const auto match=index.Find(repeated,3000,600);
    Check(!match.empty() && match.front().reference==0 &&
          match.front().confidence>.25,"audio recurrence independent of gain");
    Check(index.Find(first,700,600).empty(),"exclude overlapping contexts");
    Check(DescribeAudioContext(frames,0,600).confidence==0,"no extrapolation");
    const std::vector<TaikoSpectrumFrame> silence(100);
    Check(DescribeAudioContext(silence,800,400).confidence==0,"silent context");
}

int main() {
    SpectrumAnalysis();
    AudioRecurrence();
    Temp temp;
    const auto wav=temp.path/"source.wav";
    Check(locus::test::WriteSilentWav(wav),"wav fixture");
    std::ifstream in(wav,std::ios::binary);
    std::string audio{std::istreambuf_iterator<char>(in),{}};
    // One attack on the first mapped hit in an otherwise silent 8 kHz WAV.
    for (int i=0;i<160;++i) audio[44+2*(4000+i)+1]=i%4<2 ? 85 : -85;
    std::atomic<bool> cancelAudio{true};
    Check(AnalyzeTaikoAudio(audio,MusicFileType::Wav,750,&cancelAudio).attacks.empty(),
        "cancelled decode discards features");
    const auto envelope=AnalyzeTaikoAudio(audio,MusicFileType::Wav,750);
    Check(envelope.At(500).strength>80 && envelope.At(750).strength==0,"attack and silence");
    Check(envelope.attacks.size()<=80,"decoder stops after requested interval");
    Check(!envelope.spectrum.empty() && envelope.spectrum.size()<=20,"bounded spectrum");
    Check(AnalyzeTaikoAudio("bad",MusicFileType::Mp3,500).attacks.empty(),"unavailable analysis");
    std::ifstream ogg(fs::path(LOCUS_AUDIO_FIXTURES)/"silence.ogg",std::ios::binary);
    const std::string oggBytes{std::istreambuf_iterator<char>(ogg),{}};
    Check(!oggBytes.empty(),"OGG fixture");
    Check(!AnalyzeTaikoAudio(oggBytes,MusicFileType::Ogg,500).attacks.empty(),"Vorbis analysis");
    const auto waveform=DecodeEditorWaveform(std::vector<std::uint8_t>(audio.begin(),audio.end()),".wav");
    Check(!DecodeEditorWaveform(std::vector<std::uint8_t>(audio.begin(),audio.end()),".wav",&cancelAudio),
        "cancelled waveform is not published");
    Check(waveform && waveform->Duration()==4. && waveform->Range(0,4).sampleCount==32000 &&
          waveform->Range(.49,.53).maximum>.5f,"streaming WAV waveform");
    const auto oggWave=DecodeEditorWaveform(std::vector<std::uint8_t>(oggBytes.begin(),oggBytes.end()),".ogg");
    Check(oggWave && oggWave->Duration()>0 && oggWave->Range(0,oggWave->Duration()).sampleCount>0,
          "streaming Vorbis waveform");
    std::ifstream mp3(fs::path(LOCUS_AUDIO_FIXTURES)/"silence.mp3",std::ios::binary);
    const std::string mp3Bytes{std::istreambuf_iterator<char>(mp3),{}};
    Check(!mp3Bytes.empty(),"MP3 fixture");
    const auto mp3Wave=DecodeEditorWaveform(std::vector<std::uint8_t>(mp3Bytes.begin(),mp3Bytes.end()),".mp3");
    Check(mp3Wave && mp3Wave->Duration()>0,"streaming MP3 waveform");
    // The production pitch decoder reuses the waveform codec. Verify
    // all three native seek paths and bounded MP3 index on actual fixtures.
    const auto seekable=[&](std::string_view bytes,MusicFileType type) {
        auto decoder=OpenPcmDecoder(bytes,type);
        if (!decoder) return false;
        decoder->PrepareSeeking();
        const auto channels=decoder->Channels();
        std::vector<float> first(32*channels),again(32*channels),later(32*channels);
        const auto got=decoder->ReadFrames(first.data(),32);
        if (!got || !decoder->SeekFrame(0) ||
            decoder->ReadFrames(again.data(),got)!=got ||
            !std::equal(first.begin(),first.begin()+got*channels,again.begin())) return false;
        return decoder->SeekFrame(1) && decoder->ReadFrames(later.data(),1)==1 &&
            decoder->SeekFrame(0) && decoder->ReadFrames(again.data(),got)==got;
    };
    Check(seekable(audio,MusicFileType::Wav),"native WAV seek");
    Check(seekable(mp3Bytes,MusicFileType::Mp3),"indexed MP3 seek");
    Check(seekable(oggBytes,MusicFileType::Ogg),"native Vorbis seek");
    {
        auto decoder=OpenPcmDecoder(audio,MusicFileType::Wav);
        Check(decoder && decoder->SampleRate()==8000,"seek fixture sample rate");
        std::vector<float> block(8000*decoder->Channels());
        Check(decoder->ReadFrames(block.data(),8000)==8000,"reference first second");
        std::vector<float> slice(64*decoder->Channels());
        Check(decoder->SeekFrame(4000) && decoder->ReadFrames(slice.data(),64)==64 &&
            std::equal(slice.begin(),slice.end(),block.begin()+4000*decoder->Channels()),
            "WAV forward seek matches exact non-silent source samples");
    }
    Check(!OpenPcmDecoder("bad",MusicFileType::Wav) &&
          !OpenPcmDecoder("bad",MusicFileType::Ogg),"invalid decoder input");
    Check(AnalyzeTaikoAudio("bad",MusicFileType::Ogg,500).attacks.empty(),"invalid Vorbis");
    const auto osz=temp.path/"set.osz";
    Archive(osz,audio,true);
    using namespace locus::converter;
    std::string error;
    std::atomic<bool> cancel{true};
    Check(!Open(osz,error,&cancel),"cancelled OSZ read");
    const auto source=Open(osz,error);
    Check(source && source->maps.size()==2,error);
    Check(!Generate(*source,{0},{},error,&cancel),"cancelled OSZ generation");
    const auto set=Generate(*source,SelectAll(source->maps.size()),{},error);
    Check(set && set->charts.size()==2,error);
    const auto& song=set->manifest;
    Check(song.title=="曲" && song.artist=="Artist" && song.mapper=="Mapper","metadata");
    Check(SuggestedPackFilename(*set,{0,1})==u8"曲.locuspack","multi-difficulty filename");
    Check(SuggestedPackFilename(*set,{0})==u8"曲 ["+set->charts[0].title+"].locuspack","single-difficulty filename");
    GeneratedSet names;
    names.manifest.title="CON";
    Check(SuggestedPackFilename(names,{})=="_CON.locuspack","reserved filename");
    names.manifest.title="a/b:c?* .";
    Check(SuggestedPackFilename(names,{})=="a-b-c--.locuspack","unsafe filename characters");
    names.manifest.title="...";
    Check(SuggestedPackFilename(names,{})=="LOCUS Pack.locuspack","empty sanitized filename");
    names.manifest.title.clear();
    for (int i=0;i<100;++i) names.manifest.title+=u8"曲";
    const auto longName=SuggestedPackFilename(names,{});
    Check(longName.size()<=211 && utf8::Valid(longName),"bounded Unicode filename");
    Check(song.previewStartMs==250 && song.tempoMap.size()==2 && song.tempoMap[1].bpm==150,"timing");
    Check(!set->artwork.empty() && set->audio==audio,"assets preserved");
    for (const auto& chart:set->charts) {
        Check(ValidHeading(chart.route.turns[0].direction),"valid converted first hit");
        Check(!FirstReversal(chart.route),"no direct reversals in generated set");
        Check(chart.route.turns.size()==4 && chart.route.turns.back().timeMs==2200,"timestamps");
    }
    const auto bad=temp.path/"bad.osz";
    Archive(bad,audio,false);
    const auto batchDir=temp.path/"batch";
    fs::create_directory(batchDir);
    const auto existing=batchDir/fs::u8path(u8"曲.locuspack");
    {std::ofstream out(existing);out<<"keep me";}
    const auto batch=ConvertBatch({osz,bad,osz},batchDir,{});
    Check(batch.items.size()==3 && batch.Succeeded()==2 && !batch.cancelled,"continue after failed source");
    Check(batch.items[0].output!=batch.items[2].output && !batch.items[1].error.empty(),"distinct names and error");
    {std::ifstream in(existing);std::string value;std::getline(in,value);Check(value=="keep me","existing output preserved");}
    for (const auto& item:batch.items) if (!item.output.empty()) {
        const auto stage=temp.path/("batch-check-"+NewLocalId());
        fs::create_directory(stage);
        ValidatedPackage verified;
        Check(ExtractSongSetArchive(item.output,stage,error) && ValidateStagedPackage(stage,verified,error) &&
              verified.difficulties.size()==2,"batch exports all difficulties");
    }
    Check(ConvertBatch({osz},batchDir,{},&cancel).cancelled,"batch cancellation");
    Check(!ConvertBatch({osz},temp.path/"missing",{}).error.empty(),"invalid output folder");
    const auto incomplete=Open(bad,error);
    Check(incomplete && !Generate(*incomplete,{0},{},error),"missing audio must fail");
    const auto loose=temp.path/"map.osu";
    { std::ofstream out(loose); out<<Map("Loose",1,""); }
    const auto looseSource=Open(loose,error);
    Check(looseSource && looseSource->maps.size()==1,error);
    // Real osu! archives sometimes label PNG backgrounds as JPEG.
    const auto mislabeled=temp.path/"mislabeled.osz";
    Archive(mislabeled,audio,true,"bg.jpg");
    TaikoOptions options;
    options.weights.Set(TaikoWeight::Diagonals,0);
    options.weights.Set(TaikoWeight::Comfort,7.125);
    const auto preset=temp.path/"custom.json";
    Check(SavePreset(preset,options,error),error);
    TaikoOptions loaded;
    Check(LoadPreset(preset,loaded,error) && options==loaded,"preset round trip");
    // Old v1 presets may explicitly reward reversals. Keep all other
    // fields unchanged, but never let a legacy slot restore the mechanic.
    {
        std::ofstream out(preset);
        out<<"{\"version\":1,\"style\":0,\"grid\":0,\"variation\":0,\"weights\":[";
        for (int i=0;i<TaikoWeights::count;++i) {
            if (i) out<<',';
            const auto key=static_cast<TaikoWeight>(i);
            out<<(TaikoWeights::LegacyReversalWeight(key)?10.:options.weights.Value(key));
        }
        out<<"]}";
    }
    Check(LoadPreset(preset,loaded,error) && options==loaded &&
        loaded.weights.Value(TaikoWeight::RateReversals)==0.,"legacy reversal preferences ignored");
    { std::ofstream out(preset); out<<"{}"; }
    Check(!LoadPreset(preset,loaded,error) && options==loaded,"failed load preserves options");
    const auto normalizedSource=Open(mislabeled,error);
    Check(bool(normalizedSource),error);
    const auto normalized=Generate(*normalizedSource,{0,1},options,error);
    Check(normalized && normalized->charts.size()==2,error);
    for (const auto& chart:normalized->charts)
        Check(std::none_of(chart.route.turns.begin(),chart.route.turns.end(),
            [](const auto& turn){return IsDiagonal(turn.direction);}),"OSZ applies weights to every difficulty");
    Check(normalized->manifest.backgroundFile=="background.png","artwork normalized by signature");
    const auto exported=temp.path/"normalized.locuspack";
    Check(!Export(*normalized,{1},exported,error,&cancel) && !fs::exists(exported),"cancelled export");
    Check(Export(*normalized,{1},exported,error),error);
    const auto extracted=temp.path/"extracted";
    fs::create_directory(extracted);
    ValidatedPackage checked;
    Check(ExtractSongSetArchive(exported,extracted,error) &&
        ValidateStagedPackage(extracted,checked,error),error);
    Check(checked.difficulties.size()==1,"only the selected difficulty was exported");
    const auto& packed=checked.difficulties.begin()->second;
    Check(packed.chart.difficultyId==normalized->charts[1].difficultyId,"selected difficulty ID");
    auto reloaded=packed.chart;
    Check(PrepareChartForSong(reloaded,4.0,error),error);
    TimedRoute route;
    Check(route.Compile(reloaded.route,reloaded.offsetSeconds),"game route compiles for a generated pack");

    const auto alone=temp.path/"alone.osz",withSibling=temp.path/"with-sibling.osz";
    Archive(alone,audio,true,"bg.png",false);
    Archive(withSibling,audio,true,"bg.png",true,true);
    const auto single=Open(alone,error), combined=Open(withSibling,error);
    Check(single && combined,error);
    const auto singleSet=Generate(*single,{0},{},error);
    const auto combinedSet=Generate(*combined,SelectAll(combined->maps.size()),{},error);
    Check(singleSet && combinedSet,error);
    const auto readHard=[](const GeneratedSet& result) {
        for (const auto& chart:result.charts) if (chart.title=="Hard") return chart;
        throw std::runtime_error("Missing target difficulty");
    };
    const auto singleChart=readHard(*singleSet),batchChart=readHard(*combinedSet);
    Check(singleChart.route.turns.size()==batchChart.route.turns.size(),"independent note count");
    for (std::size_t k=0;k<singleChart.route.turns.size();++k) {
        const auto& x=singleChart.route.turns[k];
        const auto& y=batchChart.route.turns[k];
        Check(x.timeMs==y.timeMs && x.direction==y.direction,"independent difficulty generation");
    }
    BackgroundJob<bool> job;
    job.Start("Starting",[](auto& state) {
        while (!state.cancel.load(std::memory_order_relaxed)) std::this_thread::yield();
        return true;
    });
    Check(job.Busy() && !job.Poll(),"UI polling is nonblocking");
    job.Cancel();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    std::optional<bool> complete;
    while (!(complete=job.Poll()) && std::chrono::steady_clock::now()<deadline)
        std::this_thread::yield();
    Check(complete && *complete && !job.Busy(),"cancel is handed to the background job");
    std::cout<<"OSZ conversion checks passed\n";
}

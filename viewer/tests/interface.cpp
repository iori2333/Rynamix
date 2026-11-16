#include "dnx/app.h"
#include "dnx/stage_results.h"
#include "dnx/gameplay_ending.h"
#include <imgui.h>
#include "dnx/ui.h"
#include "dnx/field_renderer.h"
#include "dnx/hit_effects.h"
#include <cmath>
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>

void expect(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void click(dnx::App& app,float x,float y,bool touch=false,Uint8 button=SDL_BUTTON_LEFT) {
    if(app.transitioning())app.runFor(dnx::SceneTransition::inDuration+.25);
    SDL_Event event{};
    event.type=SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID=SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
    event.motion.which=touch ? SDL_TOUCH_MOUSEID : 0;
    event.motion.x=x;event.motion.y=y;
    SDL_PushEvent(&event);
    event={};event.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID=SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
    event.button.which=touch ? SDL_TOUCH_MOUSEID : 0;
    event.button.button=button;
    event.button.x=x;event.button.y=y;event.button.down=true;
    SDL_PushEvent(&event);
    app.runFor(.12);
    event.type=SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down=false;
    SDL_PushEvent(&event);
    app.runFor(.45);
    if(app.transitioning())app.runFor(dnx::SceneTransition::inDuration+.25);
}
int main(int argc,char** argv) try {
    const dnx::Note mixerNote{0,dnx::NoteType::Chain,1.f,2.f,1.5f,-1};
    const float mixerCenter=dnx::noteStart(mixerNote,dnx::NoteSide::Left,0)+dnx::noteWidth(mixerNote,dnx::NoteSide::Left,0)/2;
    expect(std::abs(dnx::mixerNoteCenter(mixerNote)-mixerCenter)<.001,"mixer effect anchor is the note center");
    expect(std::abs(dnx::mixerSliderStep(0,std::span(&mixerNote,1),.9,.05)-mixerCenter)<.001,"mixer slider and effects share the center anchor");
    dnx::Score run;
    expect(run.worstJudgment()==dnx::Judgment::Perfect,"initial run keeps the original pulse");
    run.perfect=2;
    expect(run.worstJudgment()==dnx::Judgment::Perfect,"all Perfect keeps the original pulse");
    run.good=1;
    ++run.perfect;
    expect(run.worstJudgment()==dnx::Judgment::Good,"Good persists through later Perfect judgments");
    run.miss=1;
    ++run.perfect;
    expect(run.worstJudgment()==dnx::Judgment::Miss,"Miss disables the indicator for the rest of the run");
    dnx::Health health;
    for(int i=0;i<5;++i)health.apply(dnx::Judgment::Miss);
    expect(std::abs(health.fraction()-.5f)<.001f,"Bleed health reports half fill after five misses");
    health.apply(dnx::Judgment::Perfect);
    health.apply(dnx::Judgment::Good);
    expect(health.current==5030,"Bleed uses original Perfect and Good healing values");
    dnx::App app;
    const auto settingsFile=std::filesystem::temp_directory_path()/std::format("rynamix-interface-{}.json",std::chrono::steady_clock::now().time_since_epoch().count());
    expect(app.init(DNX_SONGS_DIR,settingsFile),"app initialization");
    if(argc>1 && std::string_view(argv[1])=="--preferences") {
        using namespace dnx;
        app.setFrameMode(FrameMode::Fps60,false);app.runFor(.06);
        app.state().settings.gameOptions.autoplay.testSeed=1234;
        app.state().settings.gameOptions.autoplay.testWeights={70,20,10};
        click(app,580,497);
        click(app,760,497,true);
        click(app,947,497);
        click(app,1130,497,true);
        const auto saved=ViewerSettings::load(settingsFile);
        expect(saved.gameOptions.bleed && saved.gameOptions.mirror,"Bleed and Mirror save immediately after selection");
        expect(saved.gameOptions.narrow==NarrowMode::Percent75 && saved.gameOptions.autoplay.mode==AutoMode::Test,"Narrow and AUTO mode save immediately after selection");
        app.state().settings.volume=.37f;app.applySettings(true);
        expect(ViewerSettings::load(settingsFile).gameOptions.mirror,"saving global settings preserves game options");
        app.shutdown();
        App reopened;
        expect(reopened.init(DNX_SONGS_DIR,settingsFile),"application reopens with the saved preferences");
        const auto& options=reopened.state().settings.gameOptions;
        expect(options.bleed && options.mirror && options.narrow==NarrowMode::Percent75 && options.autoplay.mode==AutoMode::Test,"all game options restore at application startup");
        expect(options.autoplay.testSeed==1234 && options.autoplay.testWeights==std::array{70.,20.,10.},"TEST parameters restore with its mode");
        expect(std::abs(reopened.state().settings.volume-.37f)<.001f,"game option loading preserves the audio settings");
        reopened.setFrameMode(FrameMode::Fps60,false);reopened.runFor(.06);
        click(reopened,947,497,true);
        expect(ViewerSettings::load(settingsFile).gameOptions.narrow==NarrowMode::Percent50,"restored Narrow mode cycles and saves from its loaded value");
        reopened.shutdown();std::filesystem::remove(settingsFile);
        std::println("game option autosave and application restart checks passed");return 0;
    }
    if(argc>1 && std::string_view(argv[1])=="--display") {
        using namespace dnx;
        app.setFrameMode(FrameMode::Fps60,false);
        app.openSettings();app.runFor(.08);
        click(app,300,336,true);
        const float transparency=app.state().settings.gameplayBackgroundTransparency;
        expect(transparency>.15f && transparency<.3f,"background transparency slider accepts touch");
        expect(std::abs(ViewerSettings::load(settingsFile).gameplayBackgroundTransparency-transparency)<.001f,"background transparency persists after editing");
        click(app,930,429,true);
        expect(!app.state().settings.apFcIndicator,"AP/FC switch accepts touch");
        click(app,632,526);
        expect(app.state().settings.particleDetail==ParticleDetail::Less,"reduced particle option accepts mouse input");
        auto saved=ViewerSettings::load(settingsFile);
        expect(!saved.apFcIndicator && saved.particleDetail==ParticleDetail::Less,"display options persist together");
        click(app,1030,526,true);
        expect(app.state().settings.particleDetail==ParticleDetail::Off,"particle off option accepts touch");
        click(app,1135,654);
        saved=ViewerSettings::load(settingsFile);
        expect(saved.apFcIndicator && saved.particleDetail==ParticleDetail::More,"restore defaults resets both display options");
        SDL_Event motion{};motion.type=SDL_EVENT_MOUSE_MOTION;
        motion.motion.windowID=SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
        motion.motion.x=800;motion.motion.y=450;SDL_PushEvent(&motion);app.runFor(.06);
        SDL_Event wheel{};wheel.type=SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.windowID=SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
        wheel.wheel.y=-16;SDL_PushEvent(&wheel);app.runFor(.2);
        app.screenshot("settings-audio-titles.png",1);
        click(app,300,492,true);
        const float hitVolume=app.state().settings.hitSoundVolume;
        expect(hitVolume>.15f && hitVolume<.3f,"sound volume slider accepts touch after scrolling");
        expect(std::abs(ViewerSettings::load(settingsFile).hitSoundVolume-hitVolume)<.001f,"sound volume is saved independently");
        auto& state=app.state();
        FieldRenderer field;field.load(state.render);
        Chart chart;
        auto pulse=[&](Judgment judgment,bool enabled) {
            state.render.beginFrame(Color::rgb(0,0,0));
            field.draw(state.render,state.layout,chart,0,judgment,enabled);
            const SDL_Rect area{640,600,1,1};
            std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_RenderReadPixels(state.render.handle(),&area),SDL_DestroySurface);
            SDL_Color value;SDL_ReadSurfacePixel(surface.get(),0,0,&value.r,&value.g,&value.b,&value.a);
            return std::array{value.r,value.g,value.b};
        };
        const auto original=pulse(Judgment::Perfect,true);
        expect(pulse(Judgment::Good,false)==original && pulse(Judgment::Miss,false)==original,"disabled indicator keeps the original pulse after Good and Miss");
        const auto good=pulse(Judgment::Good,true),miss=pulse(Judgment::Miss,true);
        expect(good[1]>0 && good[0]==0 && good[2]==0 && miss==std::array<Uint8,3>{0,0,0},"enabled indicator colors Good and suppresses Miss");
        HitEffects effects;effects.load(state.render);
        const std::array notes{Note{7,NoteType::Hold,1,2,2,8},Note{8,NoteType::Sub,3,2,2,-1}};
        const std::array judgments{NoteJudgment{Judgment::Perfect,1},NoteJudgment{}};
        auto energy=[&](ParticleDetail detail,NoteSide side,RegionType region,double now,HitEffectLayer layer) {
            state.render.beginFrame(Color::rgb(0,0,0));
            effects.draw(state.render,notes,side,region,state.layout,now,2,1,judgments,layer,detail);
            std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_RenderReadPixels(state.render.handle(),nullptr),SDL_DestroySurface);
            std::uint64_t sum=0;
            for(int y=0;y<surface->h;++y)for(int x=0;x<surface->w;++x) {
                SDL_Color pixel;SDL_ReadSurfacePixel(surface.get(),x,y,&pixel.r,&pixel.g,&pixel.b,&pixel.a);
                sum+=pixel.r+pixel.g+pixel.b;
            }
            return sum;
        };
        for(auto side:{NoteSide::Center,NoteSide::Left,NoteSide::Right}) {
            for(auto region:{RegionType::Pad,RegionType::Mixer}) {
                for(double now:{1.05,1.5}) {
                    if(region==RegionType::Mixer && now>1.1)continue;
                    const auto more=energy(ParticleDetail::More,side,region,now,HitEffectLayer::Particles);
                    const auto less=energy(ParticleDetail::Less,side,region,now,HitEffectLayer::Particles);
                    const auto off=energy(ParticleDetail::Off,side,region,now,HitEffectLayer::Particles);
                    expect(more>less && less>0 && off==0,"all tracks reduce hit and sustained hold particles, or switch them off");
                }
                const auto flash=energy(ParticleDetail::More,side,region,1.05,HitEffectLayer::Flash);
                expect(flash>0 && flash==energy(ParticleDetail::Off,side,region,1.05,HitEffectLayer::Flash),"particle settings preserve judgment flashes");
            }
        }
        auto backgroundPixel=[&](float transparency) {
            state.settings.gameplayBackgroundTransparency=transparency;
            app.runFor(.06);
            const SDL_Rect area{640,180,1,1};
            std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_RenderReadPixels(state.render.handle(),&area),SDL_DestroySurface);
            SDL_Color value;SDL_ReadSurfacePixel(surface.get(),0,0,&value.r,&value.g,&value.b,&value.a);
            return static_cast<int>(value.r)+value.g+value.b;
        };
        app.setStage(0);app.runFor(.1);
        expect(backgroundPixel(0)==backgroundPixel(1),"gameplay background setting leaves the selection background unchanged");
        expect(app.loadChartAt(176,0),"one representative background chart loads");
        app.setStage(1);state.nowBars=-100;state.playing=false;app.runFor(.3);
        const int opaque=backgroundPixel(0),half=backgroundPixel(.5),transparent=backgroundPixel(1);
        expect(opaque>half && half>0 && transparent==0,"gameplay background fades continuously to black");
        app.shutdown();std::filesystem::remove(settingsFile);
        std::println("display settings, background, pulse and particle render checks passed");return 0;
    }
    if(argc>1 && std::string_view(argv[1])=="--navigation") {
        app.setFrameMode(dnx::FrameMode::Fps60,false);
        app.runFor(.06);
        for(const auto point:std::array{SDL_Point{1196,28},SDL_Point{1244,68},SDL_Point{1220,44}}) {
            click(app,700,550);
            click(app,point.x,point.y,true);
            expect(app.stage()==2,"settings touch target stays above the focused song selection window");
            click(app,1220,44);
            expect(app.stage()==0,"settings back button returns to the library");
        }
        auto* window=SDL_GetRenderWindow(app.state().render.handle());
        SDL_SetWindowSize(window,640,360);app.runFor(.1);
        click(app,350,275);
        click(app,610,22,true);
        expect(app.stage()==2,"settings touch target scales with the window");
        app.shutdown();std::filesystem::remove(settingsFile);
        std::println("navigation mouse and touch checks passed");return 0;
    }
    if(argc>1 && std::string_view(argv[1])=="--sort") {
        app.setFrameMode(dnx::FrameMode::Fps60,false);
        expect(app.loadSelectedChart(),"default library selection loads");
        const int selected=app.state().currentSong,chart=app.state().currentChart;
        expect(app.state().library.songs[selected].name=="Cosmic Pulse","Dynamix default order comes from the original SongList Index");
        app.setStage(0);app.runFor(.06);app.state().audio.seek(1);
        const auto position=app.state().audio.position();
        click(app,412,66);
        expect(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId),"sort button opens the four-choice popup");
        app.screenshot("menu-sort-popup.png",1);
        click(app,470,213,true);
        expect(app.stage()==0 && app.state().audio.isLooping() && app.state().audio.position()>position,"sorting keeps the active preview playing");
        expect(app.loadSelectedChart() && app.state().currentSong==selected && app.state().currentChart==chart,"author sort preserves selected song and difficulty");
        app.setStage(0);
        click(app,412,66);click(app,470,167);
        expect(app.loadSelectedChart() && app.state().currentSong==selected && app.state().currentChart==chart,"title sort preserves selection after reordering");
        app.setStage(0);
        click(app,947,497);
        expect(app.state().settings.gameOptions.narrow==dnx::NarrowMode::Percent75,"Narrow tile enables 75 percent");
        click(app,947,497);
        expect(app.state().settings.gameOptions.narrow==dnx::NarrowMode::Percent50,"Narrow tile selects 50 percent");
        click(app,947,497);
        expect(app.state().settings.gameOptions.narrow==dnx::NarrowMode::Off,"Narrow tile returns to Off");
        app.shutdown();std::filesystem::remove(settingsFile);
        std::println("sort popup and Narrow input checks passed");return 0;
    }
    if(argc>1 && std::string_view(argv[1])=="--pause") {
        expect(app.loadChartAt(176,0),"pause sample loads");
        app.setFrameMode(dnx::FrameMode::Fps60,false);
        app.setStage(1);app.state().playing=true;app.state().audio.play();
        app.runFor(.1);
        auto pixel=[&](int x,int y) {
            const SDL_Rect area{x,y,1,1};
            std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_RenderReadPixels(app.state().render.handle(),&area),SDL_DestroySurface);
            SDL_Color value;
            SDL_ReadSurfacePixel(surface.get(),0,0,&value.r,&value.g,&value.b,&value.a);
            return value;
        };
        app.screenshot((std::filesystem::temp_directory_path()/"rynamix-pause-playing.png").string(),1);
        const auto bright=pixel(800,690);
        click(app,640,48);
        expect(!app.state().playing,"pause button pauses playback");
        const double paused=app.state().audio.position();
        app.screenshot((std::filesystem::temp_directory_path()/"rynamix-pause-paused.png").string(),1);
        const auto dim=pixel(800,690);
        expect(dim.r+dim.g+dim.b<bright.r+bright.g+bright.b,"pause dims the whole picture");
        click(app,640,400,true);
        expect(!app.state().playing && std::abs(app.state().audio.position()-paused)<.001,"playfield touch cannot resume paused playback");
        click(app,640,48,true);
        expect(app.state().playing,"center button resumes playback");
        click(app,640,48);
        click(app,732,48,true);
        expect(app.stage()==1 && app.state().playing && app.state().audio.position()<1,"right pause control restarts the chart with touch");
        click(app,640,48);
        click(app,548,48);
        expect(app.stage()==0 && app.state().audio.isPlaying() && app.state().audio.isLooping(),"left pause control returns to the selection preview");
        dnx::GameplayEnding ending;
        ending.load(app.state().render);
        for(auto kind:{dnx::EndingKind::AllPerfect,dnx::EndingKind::FullCombo}) {
            ending.begin(kind);
            expect(!ending.update(dnx::GameplayEnding::successDuration+.1,false),"completed banner waits for the original song");
            app.state().render.beginFrame({25,45,65,255});
            ending.draw(app.state().render);
            for(auto point:std::array{SDL_Point{400,360},SDL_Point{640,360},SDL_Point{900,360},SDL_Point{640,310}}) {
                const auto color=pixel(point.x,point.y);
                expect(color.r==25 && color.g==45 && color.b==65,"finished FC/AP animation leaves no mesh, glow or dark-mask residue");
            }
        }
        app.shutdown();std::filesystem::remove(settingsFile);
        std::filesystem::remove(std::filesystem::temp_directory_path()/"rynamix-pause-playing.png");
        std::filesystem::remove(std::filesystem::temp_directory_path()/"rynamix-pause-paused.png");
        std::println("pause controls, dimming and clean ending checks passed");
        return 0;
    }

    {
        dnx::ScenePresentation layer;
        auto& renderer=app.state().render;
        renderer.beginFrame({35,65,95,255});
        layer.beginForeground(renderer);
        renderer.fillRect(0,0,1280,720,{255,255,255,255});
        layer.composeForeground(renderer,0);
        const SDL_Rect area{640,360,1,1};
        std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_RenderReadPixels(renderer.handle(),&area),SDL_DestroySurface);
        SDL_Color pixel;
        SDL_ReadSurfacePixel(surface.get(),0,0,&pixel.r,&pixel.g,&pixel.b,&pixel.a);
        expect(pixel.r==35 && pixel.g==65 && pixel.b==95,"transparent foreground retains the background instead of fading it to black");
    }
    {
        dnx::GameplayEnding ending;
        ending.load(app.state().render);
        for(auto kind:{dnx::EndingKind::AllPerfect,dnx::EndingKind::FullCombo}) {
            ending.begin(kind);
            expect(!ending.update(3.2,false),"success animation waits for music after the extended banner");
            expect(!ending.update(10,false),"music gate cannot be skipped by a completed banner");
            expect(ending.update(0,true),"finished music hands off to the common page transition");
        }
        ending.begin(dnx::EndingKind::Failed);
        expect(!ending.update(1.799,false),"FAILED keeps its extended display while the music plays");
        expect(ending.update(.002,false),"FAILED hands off without waiting for the song");
    }
    {
        auto& state=app.state();
        dnx::FieldRenderer field;
        field.load(state.render);
        dnx::Chart chart;
        auto pixel=[&](dnx::Judgment judgment,double now,int y=600) {
            state.render.beginFrame(dnx::Color::rgb(0,0,0));
            field.draw(state.render,state.layout,chart,now,judgment);
            const SDL_Rect area{640,y,1,1};
            std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(SDL_RenderReadPixels(state.render.handle(),&area),SDL_DestroySurface);
            expect(surface!=nullptr,"field pulse readback");
            SDL_Color color;
            expect(SDL_ReadSurfacePixel(surface.get(),0,0,&color.r,&color.g,&color.b,&color.a),"field pulse pixel sampling");
            return color;
        };
        const auto perfect=pixel(dnx::Judgment::Perfect,0);
        const auto good=pixel(dnx::Judgment::Good,0);
        const auto dimGood=pixel(dnx::Judgment::Good,.5);
        const auto miss=pixel(dnx::Judgment::Miss,0);
        const auto line=pixel(dnx::Judgment::Miss,0,627);
        expect(perfect.b>0 && perfect.g>0,"Perfect retains the original cyan glow");
        expect(good.g>0 && good.r==0 && good.b==0,"Good glow is green");
        expect(good.g>dimGood.g,"Good glow retains the original pulse rhythm");
        expect(miss.r==0 && miss.g==0 && miss.b==0,"Miss removes the pulse layer");
        expect(line.g>0,"Miss leaves the judgment line visible");
    }
    app.setFrameMode(dnx::FrameMode::Fps60,false);
    app.runFor(.05);
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),"initial song selection starts looping preview audio");
    const double previewDuration=app.state().audio.duration();
    app.state().audio.seek(previewDuration/2);
    click(app,100,242);
    expect(app.state().audio.isLooping() && app.state().audio.position()<1,"changing selection switches to the new preview from its beginning");
    click(app,100,162);
    const double previewPosition=app.state().audio.position();
    click(app,850,379);
    expect(app.state().audio.position()>previewPosition,"selecting difficulty does not restart the preview");
    const float dpi=ImGui::GetStyle().FontScaleDpi;
    click(app,760,497);
    expect(app.state().settings.gameOptions.mirror,"mirror option accepts mouse input");
    click(app,580,497);
    expect(app.state().settings.gameOptions.bleed,"bleed option accepts mouse input");
    click(app,1130,497);
    expect(app.stage()==0 && app.state().settings.gameOptions.autoplay.mode==dnx::AutoMode::Test,"Auto tile selects development TEST mode");
    click(app,1130,497);
    expect(app.state().settings.gameOptions.autoplay.mode==dnx::AutoMode::FullAuto,"Auto tile switches back to FULL AUTO");
    click(app,1128,642);
    expect(app.stage()==1 && app.state().playing,"mouse starts selected chart");
    expect(!app.state().audio.isLooping() && app.state().audio.duration()>previewDuration,"starting gameplay replaces the preview with non-looping full audio");
    click(app,640,400);
    expect(app.stage()==1 && app.state().playing,"playfield mouse input keeps playback running");
    click(app,640,400,true);
    expect(app.stage()==1 && app.state().playing,"playfield touch input keeps playback running");
    const auto& song=app.state().library.songs[app.state().currentSong];
    const auto original=dnx::loadChart(app.state().library.resolve(song,song.charts[app.state().currentChart].file));
    expect(std::abs(app.state().chart.notes.front().position-(5-original.notes.front().position-original.notes.front().width))<.001f,"mirror transforms center notes");
    click(app,100,30);
    expect(app.state().playing,"score display does not pause gameplay");
    click(app,640,48);
    expect(app.stage()==1 && !app.state().playing,"HUD pauses without opening settings");
    const auto pausedPosition=app.state().audio.position();
    app.runFor(.05);
    expect(std::abs(app.state().audio.position()-pausedPosition)<.001,"HUD pause freezes audio");
    click(app,640,48,true);
    expect(app.stage()==1 && app.state().playing,"HUD touch resumes without opening settings");
    expect(app.state().audio.position()>=pausedPosition,"HUD resume keeps audio position");
    app.openSettings();
    expect(app.stage()==1,"settings cannot open during gameplay");
    SDL_Event key{};
    key.type=SDL_EVENT_KEY_DOWN;key.key.key=SDLK_F3;key.key.down=true;
    SDL_PushEvent(&key);
    app.runFor(.05);
    expect(app.stage()==1 && app.state().playing,"F3 cannot open settings during gameplay");
    click(app,640,400,false,SDL_BUTTON_RIGHT);
    expect(app.stage()==1 && app.state().playing,"right click cannot open settings during gameplay");
    auto* window=SDL_GetRenderWindow(app.state().render.handle());
    app.setStage(0);
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),"returning to library restarts looping preview audio");
    float minAspect,maxAspect;
    SDL_GetWindowAspectRatio(window,&minAspect,&maxAspect);
    expect(std::abs(minAspect-16.f/9)<.001f && std::abs(maxAspect-16.f/9)<.001f,"window is locked to landscape 16:9");
    SDL_SetWindowSize(window,640,480);
    app.runFor(.1);
    expect(std::abs(ImGui::GetStyle().FontScaleDpi-dpi)<.001f,"resize preserves device DPI");
    expect(std::abs(dnx::ui::safeSize.x/dnx::ui::safeSize.y-16.f/9)<.001f,"menu retains gameplay aspect ratio");
    click(app,564,321,true);
    expect(app.stage()==1,"landscape play button accepts touch input");
    SDL_SetWindowSize(window,960,540);
    app.runFor(.1);
    expect(std::abs(ImGui::GetStyle().FontScaleDpi-dpi)<.001f,"landscape resize preserves device DPI");
    app.setStage(0);
    app.openSettings();
    app.state().settings.scrollSpeed=1.75f;
    app.applySettings(false);
    app.runFor(.05);
    click(app,915,34);
    expect(app.stage()==0,"settings return to library");
    expect(std::abs(dnx::ViewerSettings::load(settingsFile).scrollSpeed-1.75f)<.001,"closing settings persists the global scroll speed");
    for(int songIndex:{0,176}) {
        expect(app.loadChartAt(songIndex,0),"global-speed sample chart loads");
        app.setStage(1);
        app.runFor(.05);
        expect(std::abs(app.state().settings.scrollSpeed-1.75f)<.001,"changing songs preserves global scroll speed");
        app.setStage(0);
    }
    SDL_SetWindowSize(window,1280,720);
    app.state().settings.gameOptions.autoplay.mode=dnx::AutoMode::Test;
    app.state().settings.gameOptions.autoplay.testWeights={0,1,0};
    expect(app.loadChartAt(176,0),"results sample chart loads");
    app.setStage(1);
    const double fullDuration=app.state().audio.duration();
    app.seekBars(app.state().chart.lastNoteTime()+app.state().windows.miss+.01);
    app.state().playing=true;app.state().audio.play();
    app.runFor(.3);
    expect(app.stage()==1 && !app.state().playing,"full combo enters an ending animation before results");
    expect(!app.state().audio.isLooping() && std::abs(app.state().audio.duration()-fullDuration)<.001,"success animation keeps the song track until completion");
    expect(app.state().audio.isPlaying(),"success banner begins on the final judgment before the song ends");
    app.runFor(3.4);
    expect(app.stage()==1 && app.state().audio.isPlaying(),"completed banner waits while the song continues");
    app.state().audio.seek(fullDuration-.08);
    app.runFor(1.2);
    expect(app.stage()==3 && !app.state().playing,"success animation completes into results");
    const auto finalScore=app.results().score();
    expect(finalScore.total==678 && finalScore.good==678 && finalScore.miss==0,"result preserves complete TEST judgments including hold releases");
    expect(finalScore.value()==632000 && finalScore.grade()=='C',"result score and original C rank use the scoring rules");
    expect(app.state().audio.isLooping() && app.state().audio.isPlaying() && app.state().audio.duration()<fullDuration,"results starts the looping original result BGM");
    app.runFor(.05);
    expect(app.results().score().value()==finalScore.value(),"result BGM does not advance the completed score");
    click(app,900,650,true);
    expect(app.stage()==1 && app.state().playing && !app.state().audio.isLooping(),"result retry touch starts full song from the beginning");
    expect(std::abs(app.state().audio.duration()-fullDuration)<.001 && app.state().audio.position()<1,"retry replaces result BGM with full song audio");
    app.seekBars(dnx::chartBars(fullDuration-.08,app.state().chart));
    app.runFor(4.2);
    expect(app.stage()==3,"retry plays the success animation and finishes into results again");
    click(app,1100,650);
    expect(app.stage()==0 && app.state().audio.isPlaying() && app.state().audio.isLooping(),"result return button restores song preview");
    app.state().settings.gameOptions.bleed=true;
    app.state().settings.gameOptions.autoplay.testWeights={0,0,1};
    expect(app.loadChartAt(176,0),"Bleed failure sample loads");
    app.setStage(1);
    app.seekBars(5);
    app.state().playing=true;app.state().audio.play();
    app.runFor(.1);
    expect(app.stage()==1 && !app.state().playing,"lethal Bleed judgment starts the FAILED animation");
    const double failureBar=app.state().nowBars;
    const double failureAudio=app.state().audio.position();
    const auto frameMode=app.state().settings.frameMode;
    for(auto button:{SDLK_SPACE,SDLK_R,SDLK_ESCAPE,SDLK_UP,SDLK_DOWN,SDLK_F2,SDLK_F3,SDLK_LEFTBRACKET,SDLK_RIGHTBRACKET}) {
        SDL_Event event{};event.type=SDL_EVENT_KEY_DOWN;event.key.key=button;event.key.down=true;
        SDL_PushEvent(&event);
    }
    app.runFor(.12);
    expect(app.stage()==1 && !app.state().playing && app.state().audio.isPlaying(),"failure animation locks pause, restart, seek, settings and return input");
    expect(app.state().nowBars>failureBar && app.state().audio.position()>failureAudio,"notes and song audio continue during failure animation");
    expect(app.state().settings.frameMode==frameMode && std::abs(app.state().audio.duration()-fullDuration)<.001,"input cannot change pacing or replace the song during the animation");
    click(app,640,48,true);
    expect(app.stage()==1 && app.state().audio.isPlaying(),"HUD touch cannot pause the failure animation");
    app.runFor(2.7);
    expect(app.stage()==3 && !app.state().playing && app.results().failed(),"failure animation completes directly into FAILED results");
    expect(app.results().score().miss==10 && app.results().score().total==678 && app.results().score().value()==0,"failure settles the current score without judging the rest of the chart");
    expect(!app.state().audio.isPlaying() && !app.state().audio.isLoaded(),"FAILED results remain silent without loading result BGM");
    click(app,900,650,true);
    expect(app.stage()==1 && app.state().playing && app.state().audio.position()<1,"retry starts a fresh run after failure");
    app.setStage(0);
    app.state().settings.gameOptions.bleed=false;
    expect(app.loadChartAt(176,0),"ordinary clear sample loads");
    app.setStage(1);
    app.seekBars(dnx::chartBars(fullDuration-.08,app.state().chart));
    app.state().playing=true;app.state().audio.play();
    app.runFor(.3);
    app.runFor(.9);
    expect(app.stage()==3 && !app.results().failed() && app.results().score().miss==678,"ordinary completion uses only a scene fade, without a status animation");
    for(auto shortcut:{SDLK_F5,SDLK_F6,SDLK_F7,SDLK_F8}) {
        SDL_Event key{};key.type=SDL_EVENT_KEY_DOWN;key.key.key=shortcut;key.key.down=true;key.key.mod=SDL_KMOD_SHIFT;
        SDL_PushEvent(&key);app.runFor(.05);
        expect(app.stage()==3 && app.state().developmentResult,"Shift developer shortcut opens a marked result immediately");
        const auto& score=app.results().score();
        if(shortcut==SDLK_F5)expect(score.perfect==score.total,"F5 previews All Perfect");
        if(shortcut==SDLK_F6)expect(score.good==1 && score.miss==0,"F6 previews Full Combo");
        if(shortcut==SDLK_F7)expect(score.miss==1 && !app.results().failed(),"F7 previews Cleared");
        if(shortcut==SDLK_F8)expect(app.results().failed() && score.perfect==5 && score.miss==10,"F8 previews Failed with partial points");
    }
    app.shutdown();
    std::filesystem::remove(settingsFile);
    std::println("interface checks passed");
} catch(const std::exception& error) {
    std::println(stderr,"interface check failed: {}",error.what());
    return 1;
}

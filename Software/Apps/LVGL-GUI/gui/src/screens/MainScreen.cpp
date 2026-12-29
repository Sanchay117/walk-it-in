#include "gui/screens/MainScreen.hpp"
#include "gui/screens/Face.hpp"
#include "gui/model/Model.hpp"
#include "SDK/GUI/Button.hpp"
#include "SDK/GUI/LVGL/Draw.hpp"
#include <algorithm>
#include <cstdio>

namespace Btn = SDK::GUI::Button;
using namespace Walk;
using namespace Ink;

namespace {
// Show the key names users actually have in front of them.
#if defined(SIMULATOR)
#define SELECT_KEY "3"
#define BACK_KEY "4"
#else
#define SELECT_KEY "R1"
#define BACK_KEY "R2"
#endif
const auto& small = poppins_regular_14;
const auto& body = poppins_regular_16;
const auto& bold = poppins_semibold_20;
const auto& title = poppins_semibold_25;
const auto& big = poppins_semibold_30;

const char* const names[] = {"Try demo", "Walk pace", "Run pace", "Buffer", "Finish", "Haptics",
                             "How to use", "Weekly goal", "FIT export", "This week", "History", "Exit app"};
enum MenuItem { HelpItem=6, GoalItem, FitItem, WeekItem, HistoryItem };
const char* const finishes[] = {"Walk home","Last 5 min","Last 1 km","Max run"};
const char* const prompts[] = {"Walk all the way back","Walk for five minutes","Walk the last km","Run the whole way"};
constexpr int Items = sizeof(names)/sizeof(names[0]);
constexpr int Pages = 4;
const char* const compass[] = {"N","NE","E","SE","S","SW","W","NW"};

const char* paceSource(PaceSource source)
{
    switch (source) {
    case PaceSource::Learning: return "Learning";
    case PaceSource::Live: return "GPS pace";
    case PaceSource::Recent: return "Last pace";
    case PaceSource::NoSpeed: return "No speed";
    default: return "Set pace";
    }
}

void timeOfDay(char* out, int sec)
{
    const unsigned minutes = static_cast<unsigned>(sec)/60 % 1440;
    std::snprintf(out, 6, "%02u:%02u",minutes/60,minutes%60);
}

void distance(char* out, int m)
{
    if (m < 1000) std::snprintf(out, 16, "%d m",m);
    else std::snprintf(out, 16, "%d.%02d km", (m+5)/1000, ((m+5)%1000)/10);
}

void pace(char* out, int s)
{
    const unsigned seconds = static_cast<unsigned>(s);
    std::snprintf(out, 12, "%u:%02u",seconds/60,seconds%60);
}

void setting(char* out, int item, const Preferences& p)
{
    switch (item) {
    case 1: pace(out,p.walk); break;
    case 2: pace(out,p.run); break;
    case 3: std::snprintf(out,16,"%d min",p.reserve); break;
    case 4: std::snprintf(out,16,"%s",finishes[int(p.finish)]); break;
    case 5: std::snprintf(out,16,"%s",p.buzz ? "On" : "Off"); break;
    case GoalItem: std::snprintf(out,16,"%d day%s",p.goal,p.goal == 1 ? "" : "s"); break;
    case FitItem: std::snprintf(out,16,"%s",p.fit ? "On" : "Off"); break;
    default: out[0] = 0;
    }
}

int bound(int n, int low, int high)
{
    return std::max(low,std::min(n,high));
}
} // namespace

MainScreen::MainScreen(Model& m) : model(m)
{
    panel = lv_obj_create(nullptr);
    SDK::LVGL::Draw::applyScreen(panel);
    lv_obj_add_event_cb(panel, [](lv_event_t* e) {
        auto& self = *static_cast<MainScreen*>(lv_event_get_user_data(e));
        self.key(static_cast<uint8_t>(lv_event_get_key(e)));
    },LV_EVENT_KEY,this);
    lv_obj_add_event_cb(panel, [](lv_event_t* e) {
        auto& self = *static_cast<MainScreen*>(lv_event_get_user_data(e));
        Face face(lv_event_get_layer(e));
        self.draw(face);
    },LV_EVENT_DRAW_MAIN,this);
    model.bind(this);
}

void MainScreen::update(const View& next, Notice n)
{
    if (page == Page::Connect && !next.canConnect) page = Page::Main;
    if (next.signal == Signal::Good && (v.signal == Signal::Gap || v.signal == Signal::OffPath))
        tab = 0;
    if (!synced || (v.leg != Leg::Ready && next.leg == Leg::Ready))
        target = ((next.now + 1800 + 299) / 300) * 300;
    if (next.leg != v.leg) {
        if (next.leg != Leg::Back || page != Page::End) page = Page::Main;
        tab = 0;
        notice = Notice::None;
    }
    if ((!synced || v.leg != Leg::Ready) && next.leg == Leg::Ready && !next.prefs.guideSeen)
        page = Page::Guide;
    synced = true;
    v = next;
    if (n != Notice::None) {
        notice = n;
        shown = lv_tick_get();
    } else if (lv_tick_elaps(shown) > 2200) {
        notice = Notice::None;
    }
    lv_obj_invalidate(panel);
}

void MainScreen::progress(const Progress& data)
{
    log = data;
    lv_obj_invalidate(panel);
}

void MainScreen::adjust(int dir)
{
    if (page == Page::History && log.total) {
        cursor = (cursor-dir+log.total)%log.total;
        model.send(Task::Browse,cursor);
    } else if (page == Page::Menu) {
        item = (item - dir + Items) % Items;
    } else if (page == Page::Edit) {
        switch (item) {
        case 1: edit.walk = bound(edit.walk+15*dir,std::max(600,edit.run+15),1200); break;
        case 2: edit.run = bound(edit.run+15*dir,180,edit.walk-15); break;
        case 3: edit.reserve = bound(edit.reserve+dir,0,15); break;
        case 4: edit.finish = Finish((int(edit.finish)+dir+4)%4); break;
        case 5: edit.buzz = !edit.buzz; break;
        case GoalItem: edit.goal = bound(edit.goal+dir,1,7); break;
        case FitItem: edit.fit = !edit.fit; break;
        default: break;
        }
    } else if (page == Page::Main && v.leg == Leg::Ready) {
        const int min = v.now/60 + v.prefs.reserve + 1;
        target = 60 * bound(target/60 + dir,min,v.now/60+720);
    } else if (page == Page::Main && v.leg == Leg::Home && !v.demo) {
        page = dir == 1 ? Page::Week : Page::History;
        cursor = 0;
        model.send(Task::Browse,0);
    } else if (page == Page::Main && v.leg != Leg::Home) {
        tab = (tab - dir + Pages) % Pages;
    }
}

void MainScreen::key(uint8_t k)
{
    if (!synced) return;
    if (k == Btn::L1_PRESS || k == Btn::L2_PRESS) {
        pressed = lv_tick_get();
        held = k == Btn::L1_PRESS ? 1 : -1;
        return;
    }
    if (k == Btn::L1_RELEASE || k == Btn::L2_RELEASE) {
        if (held && page == Page::Main && v.leg == Leg::Ready && lv_tick_elaps(pressed) >= 500) {
            adjust(10*held);
            lv_obj_invalidate(panel);
        }
        held = 0;
        return;
    }
    if (k != Btn::L1 && k != Btn::L2 && k != Btn::R1 && k != Btn::R2) return;
    notice = Notice::None;
    held = 0;
    const bool ok = k == Btn::R1;
    if (page == Page::Guide) {
        if (ok) {
            if (!v.prefs.guideSeen) {
                auto prefs = v.prefs;
                prefs.guideSeen = true;
                model.send(Task::Save,0,prefs);
            }
            page = Page::Main;
        } else if (k == Btn::R2) {
            item = v.prefs.guideSeen ? HelpItem : 0;
            page = Page::Menu;
        }
    } else if (page == Page::Connect) {
        if (ok && v.canConnect) model.send(Task::ConnectGap);
        if (ok || k == Btn::R2) page = Page::Main;
    } else if (page == Page::End && k == Btn::L2 && !v.demo) {
        model.send(Task::Reset);
        page = Page::Main;
    } else if (k == Btn::L1 || k == Btn::L2) {
        adjust(k == Btn::L1 ? 1 : -1);
    } else if (page == Page::Week || page == Page::History) {
        if (ok) page = page == Page::Week ? Page::History : Page::Week;
        else page = v.leg == Leg::Home ? Page::Main : Page::Menu;
    } else if (page == Page::End) {
        if (ok) model.send(v.demo || v.covered < 25 ? Task::Reset : Task::FinishHere);
        page = Page::Main;
    } else if (page == Page::Edit) {
        if (ok) model.send(Task::Save,0,edit);
        page = Page::Menu;
    } else if (page == Page::Menu) {
        if (!ok) page = v.prefs.guideSeen ? Page::Main : Page::Guide;
        else if (item == 0) model.send(Task::Demo);
        else if (item == HelpItem) page = Page::Guide;
        else if (item == WeekItem || item == HistoryItem) {
            page = item == WeekItem ? Page::Week : Page::History;
            cursor = 0;
            model.send(Task::Browse,0);
        }
        else if (item == Items-1) model.exitApp();
        else { page = Page::Edit; edit = v.prefs; }
    } else if (v.leg == Leg::Ready) {
        if (ok) model.send(Task::Start,target);
        else { page = Page::Menu; item = 0; }
    } else if (v.leg == Leg::Home) {
        if (ok) model.send(Task::Reset);
        else model.exitApp();
    } else if (!ok) {
        page = Page::End;
    } else if (v.signal != Signal::Good) {
        if (v.signal == Signal::Gap && v.canConnect && tab != 1) page = Page::Connect;
        else tab = tab==1 ? 0 : 1;
    } else if (v.leg == Leg::Out) {
        model.send(Task::Turn);
    } else {
        tab = 0;
    }
    lv_obj_invalidate(panel);
}

void MainScreen::draw(Face& f) const
{
    if (!synced) { f.logo(120,119); return; }
    if (page == Page::Guide) guide(f);
    else if (page == Page::Week) week(f);
    else if (page == Page::History) history(f);
    else if (page == Page::Menu || page == Page::Edit) options(f);
    else if (page == Page::Connect) {
        char gap[32];
        std::snprintf(gap,sizeof gap,"%d m missing",v.deviation);
        f.edges(false,sun,gray);
        f.text(120,30,small,"GPS GAP",sun,2);
        f.text(120,63,bold,"Straight path?");
        f.text(120,94,body,gap);
        f.text(120,119,small,"Estimate with a line",gray);
        f.pill(158,165,SELECT_KEY "  Connect",sun);
        f.text(120,197,body,BACK_KEY "  Cancel");
    } else if (page == Page::End) {
        const bool save = !v.demo && v.covered >= 25;
        f.edges(false,save ? mint : coral,white);
        f.text(120,40,body,v.demo ? "DEMO" : "WALK IT IN",gray,1);
        f.text(120,77,title,v.demo ? "End demo?" : "End trip?");
        f.pill(119,168,save ? SELECT_KEY "  Save trip" : SELECT_KEY "  Discard",save ? mint : coral);
        if (save) {
#if defined(SIMULATOR)
            f.text(120,162,body,"2  Discard",coral);
#else
            f.text(120,162,body,"L2  Discard",coral);
#endif
        } else f.text(120,162,small,v.demo ? "Demo won't save" : "Under 25 metres",gray);
        f.text(120,195,body,BACK_KEY "  Resume");
    }
    else if (v.leg == Leg::Ready) ready(f);
    else if (v.leg == Leg::Home) finish(f);
    else {
        if (v.signal != Signal::Good && tab != 1) warning(f);
        else if (tab == 1) route(f);
        else if (tab == 2) details(f);
        else if (tab == 3) plan(f);
        else live(f);
        f.edges(true,v.leg == Leg::Out ? mint : gray,gray);
        for (int i=0;i<Pages;i++) f.dot(120+(2*i-Pages+1)*6,224,i == tab ? 4 : 2,i == tab ? white : line);
    }
    if (notice != Notice::None) {
        const char* message = notice == Notice::NoFix ? "Wait for GPS" :
                              notice == Notice::TooNear ? "Go 25 m first" :
                              notice == Notice::TooSoon ? "Set a later time" :
                              notice == Notice::FitFailed ? "FIT failed" : "Save failed";
        const int y = v.leg == Leg::Ready && page == Page::Main ? 184 : 169;
        f.bar(120,y,192,39,17,black);
        f.pill(y,184,message,sun);
    }
}

void MainScreen::guide(Face& f) const
{
    f.edges(false,mint,gray);
    f.logo(120,22);
    f.text(120,50,bold,"Out and back");
    f.text(120,78,body,"Set a walk pace",mint);
    f.text(120,98,body,"you can keep up.",mint);
    f.line(45,114,195,114,1,line);
    f.text(120,131,body,"Press " SELECT_KEY " at the turn.");
    f.text(120,151,body,"Retrace your route.");
    f.pill(184,140,SELECT_KEY "  Got it",mint);
    f.text(120,214,small,BACK_KEY "  Setup");
}

void MainScreen::ready(Face& f) const
{
    char t[6], str[48], value[12];
    timeOfDay(t,target);
    const bool good = v.signal == Signal::Good;
    const bool future = target > v.now+60*v.prefs.reserve;
    f.edges(true,good && future ? mint : line,gray);
    f.logo(120,20);
    std::snprintf(str,sizeof str,"Home by   /   %d min",(target-v.now+59)/60);
    f.text(120,45,small,future ? str : "Set a later time",future ? white : sun);
    f.text(120,82,poppins_semibold_60,t,future ? white : sun);
    f.line(19,79,29,79,2,white);
    f.line(24,74,24,84,2,white);
    f.line(10,148,18,148,2,white);
    pace(value,v.prefs.walk);
    std::snprintf(str,sizeof str,"Walk %s",value);
    f.text(70,122,body,str,mint);
    pace(value,v.prefs.run);
    std::snprintf(str,sizeof str,"Run %s",value);
    f.text(171,122,body,str,sun);
    std::snprintf(str,sizeof str,"%s / %d min buffer",finishes[int(v.prefs.finish)],v.prefs.reserve);
    f.text(120,148,small,str,white);
    f.pill(184,152,good ? SELECT_KEY "  Start" : "Finding GPS",good && future ? mint : gray);
    f.text(120,214,small,BACK_KEY "  Setup");
}

void MainScreen::options(Face& f) const
{
    char str[16];
    const bool editing = page == Page::Edit;
    setting(str,item,editing ? edit : v.prefs);
    f.edges(true,mint,gray);
    f.text(120,28,small,editing ? "ADJUST" : "SETUP",mint,2);
    if (editing) {
        f.text(120,66,bold,names[item]);
        f.text(120,106,item >= 4 ? title : poppins_semibold_40,str);
        f.text(120,143,item == 4 ? small : body,item == FitItem ? "Save GPS track" :
                           item == GoalItem ? "Active days" : item == 4 ? prompts[int(edit.finish)] :
                           item == 1 ? "min/km walking" : item == 2 ? "min/km running" :
                           item == 3 ? "Before deadline" : "Vibration cues",gray);
        f.text(31,82,bold,"+");
        f.text(31,156,bold,"-");
        f.pill(178,124,SELECT_KEY "  Save",mint);
        f.text(120,211,small,BACK_KEY "  Cancel");
    } else {
        // Keep the four trip settings together on the first screen.
        const int first = item < 5 ? 0 : bound(item-2,4,Items-5);
        for (int row=0; row<5; ++row) {
            const int i = first+row, y=57+row*30;
            const bool selected = i==item;
            if (selected) f.bar(120,y,row==0 || row==4 ? 178 : 196,29,13,forest);
            setting(str,i,v.prefs);
            const char* value = i==0 ? "1 min" : str;
            f.text(*value ? 79 : 120,y,small,names[i],selected ? white : gray);
            f.text(163,y,small,value,selected ? mint : white);
        }
        f.text(120,207,small,notice == Notice::SaveFailed || !v.saved ? "Unsaved" : SELECT_KEY " Select   " BACK_KEY " Back");
    }
}

void MainScreen::live(Face& f) const
{
    const auto& pred = v.forecast;
    char by[6], walk[6], run[6], metres[16], str[40];
    timeOfDay(by,v.deadline);
    timeOfDay(walk,pred.walkAt+59);
    timeOfDay(run,pred.runAt+59);
    distance(metres,v.remaining);
    std::snprintf(str,sizeof str,"%s %s",v.demo ? "DEMO BY" : v.estimated ? "EST. BY" : "HOME BY",by);
    f.text(120,24,small,str,v.estimated ? sun : white);
    f.person(48,52,false);
    f.person(151,52,true);
    f.text(88,52,body,"Walk",mint);
    f.text(192,52,body,"Run",sun);
    f.line(120,44,120,115,1,line);
    f.text(67,86,big,walk,pred.walkAt > v.deadline ? coral : white);
    f.text(174,86,big,run,pred.runAt > v.deadline ? coral : white);
    f.text(67,111,small,paceSource(v.walkSource),v.walkSource==PaceSource::Live ? mint : gray);
    f.text(174,111,small,paceSource(v.runSource),v.runSource==PaceSource::Live ? mint : sun);
    const bool out = v.leg == Leg::Out;
    const bool maxRun = v.prefs.finish == Finish::MaxRun;
    if (out && pred.advice == Advice::Open && !v.stopped) {
        distance(metres,pred.extraMetres);
        std::snprintf(str,sizeof str,"%s to turn",metres);
    } else {
        std::snprintf(str,sizeof str,v.stopped ? "Stopped  /  %s" : "%s home",metres);
    }
    f.text(120,136,body,str,v.stopped ? sun : white);
    const char* hint = str;
    uint32_t color = mint;
    switch (pred.advice) {
    case Advice::Open: {
        char left[12];
        pace(left,v.stopped ? pred.planSlack : pred.extraSeconds);
        std::snprintf(str,sizeof str,v.stopped ? "Can wait %s" : "Turn in %s",left);
        break;
    }
    case Advice::LastWalk: hint = v.prefs.finish == Finish::WalkHome ? "Turn to walk" : "Turn now"; break;
    case Advice::RunOnly: hint = v.prefs.finish == Finish::WalkHome ? "Run needed" : "Shorter walk"; color = sun; break;
    case Advice::Turn: hint = "Turn now"; color = coral; break;
    case Advice::Walk: hint = "Walk it in"; break;
    case Advice::Run:
        distance(metres,((pred.runFirst+9)/10)*10);
        std::snprintf(str,sizeof str,"Run %s",metres);
        hint = str;
        color = sun;
        break;
    case Advice::Tight: hint = out ? "Turn now" : "Buffer in use"; color = coral; break;
    case Advice::Late: hint = "Likely late"; color = coral; break;
    default: break;
    }
    f.pill(169,178,hint,color);
    const bool canWalk = !maxRun && pred.runFirst + 10 < v.remaining;
    f.text(120,200,body,out ? SELECT_KEY "  Turn back" :
           pred.advice == Advice::Run && canWalk ? "then walk" :
           pred.advice == Advice::Tight || pred.advice == Advice::Late ? "Run back" : "Heading home");
}

void MainScreen::plan(Face& f) const
{
    char time[12], metres[16], label[42];
    const auto& p = v.forecast;
    const bool out = v.leg == Leg::Out;
    const bool achievable = p.planSlack >= 0;
    f.text(120,25,small,v.demo ? "DEMO PLAN" : v.estimated ? "EST. ROUTE" : "YOUR PLAN",v.estimated ? sun : mint,1);
    f.text(120,54,bold,finishes[int(v.prefs.finish)]);
    f.line(45,74,195,74,1,line);
    if (out) {
        pace(time,p.extraSeconds);
        distance(metres,p.extraMetres);
        f.text(120,101,big,time,achievable ? white : sun);
        std::snprintf(label,sizeof label,"%s further out",metres);
        f.text(120,129,body,achievable ? label : "Turn back now",gray);
    } else {
        distance(metres,std::max(0,v.remaining-p.runFirst));
        f.text(120,101,big,metres,mint);
        f.text(120,129,body,"Walking finish",gray);
    }
    pace(time,std::max(0,p.planSlack));
    std::snprintf(label,sizeof label,"Stop up to %s",time);
    f.text(120,162,body,achievable ? label : "Plan overdue",achievable ? mint : sun);
    if (v.climb) {
        pace(time,v.climb*ClimbCost);
        std::snprintf(label,sizeof label,"%d m up  +%s",v.climb,time);
    } else std::snprintf(label,sizeof label,"%d min buffer",v.prefs.reserve);
    f.text(120,191,small,label,v.climb ? sun : gray);
}

void MainScreen::route(Face& f) const
{
    char metres[16];
    distance(metres,v.remaining);
    const bool good = v.signal == Signal::Good;
    f.text(120,25,small,v.demo ? "DEMO TRAIL" : v.estimated ? "EST. TRAIL" : "YOUR TRAIL",v.estimated ? sun : white,1);
    f.text(120,52,body,good ? (v.leg == Leg::Out ? "Outbound" : "Heading home") :
           v.signal == Signal::OffPath ? "Off route" :
           v.signal == Signal::Gap ? "Green marks last fix" : "Last known trail",
           good ? gray : v.signal == Signal::Gap ? mint : coral);
    for (int i=1;i<v.points;i++) {
        auto a = v.map[i-1], b = v.map[i];
        f.line(120+a.x,117+a.y,120+b.x,117+b.y,4,good ? mint : gray);
    }
    if (v.points) {
        if (good && v.leg == Leg::Out) {
            const auto last = v.map[v.points-1];
            f.line(120+last.x,117+last.y,120+v.here.x,117+v.here.y,4,mint);
        }
        int x=120+v.map[0].x, y=117+v.map[0].y;
        f.dot(x,y,8,black);
        f.dot(x,y,6,sun);
        f.dot(x,y,2,black);
        if (v.signal==Signal::Gap) {
            f.dot(120+v.anchor.x,117+v.anchor.y,7,black);
            f.dot(120+v.anchor.x,117+v.anchor.y,5,mint);
        }
        x=120+v.here.x; y=117+v.here.y;
        f.dot(x,y,8,black);
        f.dot(x,y,6,good ? white : coral);
    }
    const bool guide = v.signal==Signal::Gap || v.signal==Signal::OffPath;
    if (guide) std::snprintf(metres,sizeof metres,"%d m %s",v.deviation,compass[v.direction]);
    f.text(120,189,bold,good || guide ? metres : "Check GPS");
    if (good && v.climb) std::snprintf(metres,sizeof metres,"%d m up",v.climb);
    f.text(120,209,small,good && v.climb ? metres : "North up",good && v.climb ? sun : gray);
}

void MainScreen::details(Face& f) const
{
    char str[48], a[12], b[12];
    f.text(120,27,small,v.demo ? "DEMO MIN/KM" : "MIN/KM",mint,2);
    pace(a,v.walkPace); pace(b,v.runPace);
    f.text(68,61,body,"Walk",mint);
    f.text(171,61,body,"Run",sun);
    f.text(68,90,title,a);
    f.text(171,90,title,b);
    f.text(68,115,small,paceSource(v.walkSource),v.walkSource==PaceSource::Live ? mint : gray);
    f.text(171,115,small,paceSource(v.runSource),v.runSource==PaceSource::Live ? mint : sun);
    f.line(38,132,202,132,1,line);
    const int spare = v.deadline-v.now;
    const int secs = spare < 0 ? -spare : spare;
    std::snprintf(str,sizeof str,"%d:%02d %s",secs/60,secs%60,spare<0 ? "over" : "left");
    f.text(120,157,bold,str);
    std::snprintf(str,sizeof str,"%d min buffer",v.prefs.reserve);
    f.text(120,189,body,str,gray);
}

void MainScreen::warning(Face& f) const
{
    const bool lost = v.signal == Signal::Lost;
    const bool off = v.signal == Signal::OffPath;
    char str[32], by[6];
    timeOfDay(by,v.deadline);
    std::snprintf(str,sizeof str,"%s %s",v.demo ? "DEMO BY" : "HOME BY",by);
    f.text(120,30,body,str);
    if (v.signal==Signal::Gap || off) {
        f.text(120,62,title,off ? "Off route" : "GPS gap",sun);
        std::snprintf(str,sizeof str,"%d m %s",v.deviation,compass[v.direction]);
        f.text(120,100,big,str);
        f.text(120,127,body,off ? "Rejoin the trail" : "Back to last fix");
        f.pill(162,177,v.canConnect ? SELECT_KEY "  Gap options" : SELECT_KEY "  See trail",sun);
        f.text(120,197,small,"ETAs hidden",gray);
        return;
    }
    f.dot(120,73,18,sun);
    f.text(120,73,title,"!",black);
    f.text(120,117,title,lost ? "GPS lost" : "Finding GPS",sun);
    f.text(120,149,body,"Waiting for a fix");
    f.text(120,185,body,"ETAs hidden",gray);
}

void MainScreen::finish(Face& f) const
{
    char str[40], when[6], total[16];
    timeOfDay(when,v.now);
    distance(total,v.covered);
    const int delta = v.deadline-v.now;
    const uint32_t color = delta >= 0 ? mint : sun;
    f.edges(!v.demo,mint,gray);
    f.logo(120,27);
    f.text(120,53,small,v.demo ? "DEMO DONE" :
           v.prefs.fit ? (v.fitSaved ? "FIT SAVED" : "FIT FAILED") :
           v.endedEarly ? "TRIP DONE" : "BACK HOME",color,2);
    f.text(120,93,poppins_semibold_40,when);
    const int secs = delta < 0 ? -delta : delta;
    std::snprintf(str,sizeof str,"%d:%02d %s",secs/60,secs%60,delta >= 0 ? "early" : "late");
    f.text(120,128,bold,!v.demo && !v.logged ? "Save failed" : v.endedEarly ? "Ended here" :
           delta == 0 ? "On time" : str,!v.demo && !v.logged ? coral : color);
    const int elapsed = v.now-v.started;
    std::snprintf(str,sizeof str,"%s  /  %d:%02d",total,elapsed/60,elapsed%60);
    f.text(120,154,body,str,gray);
    f.pill(185,130,SELECT_KEY "  New",mint);
#if defined(SIMULATOR)
    const char* actions = "1 Stats   4 Exit";
#else
    const char* actions = "L1 Stats   R2 Exit";
#endif
    f.text(120,211,small,v.demo ? BACK_KEY "  Exit" : actions);
}

void MainScreen::week(Face& f) const
{
    char str[48], run[16], walk[16];
    const auto& w = log.week;
    f.edges(false,mint,gray);
    f.text(120,23,small,"THIS WEEK",mint,2);
    int active = 0;
    for (int i=0;i<7;++i) {
        const char day[] = {"MTWTFSS"[i],0};
        const bool done = (w.days & (1<<i)) != 0;
        if (done) ++active;
        const int x = 42+26*i;
        f.dot(x,55,11,done ? mint : forest);
        f.text(x,55,small,day,done ? black : white);
        if (i == log.weekday) f.bar(x,71,11,3,1,sun);
    }
    std::snprintf(str,sizeof str,"%d/%d days    %d/%d on time",active,v.prefs.goal,int(w.onTime),int(w.count));
    f.text(120,88,small,str,active >= v.prefs.goal ? mint : white);
    distance(run,w.runMetres);
    distance(walk,w.walkMetres);
    f.person(41,119,true);
    f.person(138,119,false);
    f.text(85,119,small,run,sun);
    f.text(182,119,small,walk,mint);
    f.line(43,142,197,142,1,line);
    std::snprintf(str,sizeof str,"Streak %d   Best %d",log.current,log.best);
    f.text(120,166,body,str);
    f.text(120,201,small,SELECT_KEY " Trips   " BACK_KEY " Back",gray);
}

void MainScreen::history(Face& f) const
{
    char str[48], value[16], duration[12], when[6];
    const auto& e = log.outing;
    f.edges(log.total > 1,mint,gray);
    if (!log.total) {
        f.logo(120,54);
        f.text(120,97,bold,"No trips yet");
        f.text(120,132,body,"Save a real outing",gray);
        f.text(120,155,body,"to see it here.",gray);
    } else {
        timeOfDay(when,e.time);
        std::snprintf(str,sizeof str,"%02d/%02d  %s",int(e.date),int(e.month),when);
        f.text(120,24,small,str,mint);
        distance(value,e.metres());
        pace(duration,e.elapsed);
        std::snprintf(str,sizeof str,"%s   %s",value,duration);
        f.text(120,53,body,str);
        for (int row=0;row<2;++row) {
            const int y = 88+row*32;
            f.person(55,y,!row);
            distance(value,row ? e.walkMetres : e.runMetres);
            pace(duration,row ? e.walkSeconds : e.runSeconds);
            f.text(106,y,body,value,row ? mint : sun);
            f.text(177,y,body,duration);
        }
        const auto gap = e.margin < 0 ? -e.margin : e.margin;
        pace(duration,gap);
        std::snprintf(str,sizeof str,"%s %s",duration,e.margin < 0 ? "late" : "early");
        f.text(120,151,body,!e.returned ? "Ended here" : e.margin == 0 ? "On time" : str,
               !e.returned ? gray : e.margin < 0 ? sun : mint);
        std::snprintf(str,sizeof str,"%d / %d   %d m up%s",log.index+1,log.total,int(e.climbed),
                      e.fitSaved ? "   FIT" : "");
        f.text(120,175,small,str,gray);
    }
    f.text(120,203,small,SELECT_KEY " Week   " BACK_KEY " Back");
}

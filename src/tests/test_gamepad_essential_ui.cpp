bool checkMoreSettingsController(class Option& option);
#include "SceneFixtureMembers.h"
#include "../Component/Button.h"
#include "../Component/Scrollbar.h"
#include "../Component/TextLayout.h"
#include "../Component/TransImage.h"
#include "../Engine/Engine.h"
#include "../JxqyEngineVersion.h"
#include "../File/File.h"
#include "../File/INIReader.h"
#include "../Game/Config/Config.h"
#include "../Game/Game.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/Menu/Menu.h"
#include "../Game/GameManager/SaveFileManager.h"
#include "../Game/Menu/ColumnMenu.h"
#include "../Game/Menu/BottomMenu.h"
#include "../Game/Menu/BuySellMenu.h"
#include "../Game/Menu/ChooseMenu.h"
#include "../Game/Menu/ControllerHelpOverlay.h"
#include "../Game/Menu/ControllerPromptPresenter.h"
#include "../Game/Menu/Dialog.h"
#include "../Game/Menu/MenuSurfaceCatalog.h"
#include "../Game/Menu/MsgBox.h"
#include "../Game/Menu/NpcInfoPanel.h"
#include "../Game/Menu/Option.h"
#include "../Game/Menu/SaveLoad.h"
#include "../Game/Menu/StateMenu.h"
#include "../Game/Menu/SystemNotice.h"
#include "../Game/Menu/System.h"
#include "../Game/Menu/TimerMenu.h"
#include "../Game/Menu/ToolTip.h"
#include "../Game/Menu/TopMenu.h"
#include "../Game/Menu/YesNo.h"
#include "../Game/Scene/Title.h"
#include "../Game/Scene/TitleTeam.h"
#include "../Game/Scene/VideoPage.h"
#include "../Resource/ResourceManager.h"
#include "../Resource/ResourceSelectScene.h"
#include "HeadlessPhysicalInputTestHarness.h"
#include "TestTemporaryDirectory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <tuple>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

void setNpcInfoFriendlyTargetForTests(GameController& controller, const std::shared_ptr<NPC>& target);
bool engineFontMatchesForTests(const std::vector<char>& expected);
bool engineCursorEmptyForTests();

class ResourceManagerPolicyTestAccess
{
public:
    explicit ResourceManagerPolicyTestAccess(const ResourceManifest& manifest)
        : previous(ResourceManager::instance().activeManifest)
    { ResourceManager::instance().activeManifest = manifest; }
    ~ResourceManagerPolicyTestAccess() { ResourceManager::instance().activeManifest = previous; }

#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
	static std::string exchangeWritableResourceCollectionRoot(std::string root)
	{
		root.swap(ResourceManager::instance().writableResourceCollectionRoot);
		return root;
	}

	static bool programUpdateCacheCleanupPreservesData()
	{
		const auto root = makeUniqueTestDirectory("jxqy-program-cache-cleanup");
		const auto workspace = root / "bin" / ".jxqy-program-update";
		const auto assets = root / "assets";
		const auto save = root / "save";
		std::filesystem::create_directories(workspace / "download");
		std::filesystem::create_directories(workspace / "staging");
		std::filesystem::create_directories(assets / ".jxqy-update" / "downloads");
		std::filesystem::create_directories(save);
		const auto write = [](const std::filesystem::path& path)
		{
			std::ofstream(path, std::ios::binary) << "keep";
		};
		const std::vector<std::filesystem::path> protectedFiles = {
			root / "bin" / "live-program.bin", assets / "game.bin",
			assets / ".jxqy-update" / "downloads" / "resource.part", save / "game.ini"
		};
		for (const auto& path : protectedFiles)
		{
			write(path);
		}
		write(workspace / "old-version.zip");
		write(workspace / "download" / "program-update.download");
		write(workspace / "staging" / "pending-program.bin");
		auto& manager = ResourceManager::instance();
		const std::string previousRoot = manager.writableResourceCollectionRoot;
		manager.writableResourceCollectionRoot = assets.generic_u8string();
		ResourceSelectScene::cleanupProgramUpdateCacheAtStartup();
		bool ok = !std::filesystem::exists(workspace);
		ResourceSelectScene::cleanupProgramUpdateCacheAtStartup();
		for (const auto& path : protectedFiles)
		{
			std::ifstream input(path, std::ios::binary);
			ok = std::string(std::istreambuf_iterator<char>(input), {}) == "keep" && ok;
		}

		std::filesystem::create_directories(workspace / "previous");
		std::filesystem::create_directories(workspace / "staging");
		std::filesystem::create_directories(workspace / "download");
		write(workspace / "previous" / "recovery-program.bin");
		write(workspace / "staging" / "pending-program.bin");
		write(workspace / "download" / "program-update.download");
		ResourceSelectScene::cleanupProgramUpdateCacheAtStartup();
		ok = std::filesystem::exists(workspace / "previous" / "recovery-program.bin") &&
			std::filesystem::exists(workspace / "staging" / "pending-program.bin") &&
			!std::filesystem::exists(workspace / "download") && ok;

		std::filesystem::remove_all(workspace);
		write(workspace);
		ResourceSelectScene::cleanupProgramUpdateCacheAtStartup();
		ok = std::filesystem::is_regular_file(workspace) && ok;
		manager.writableResourceCollectionRoot = previousRoot;
		std::filesystem::remove_all(root);
		return ok;
	}
#endif
private:
    ResourceManifest previous;
};

class GamepadEssentialUITestAccess
{
public:
	static Element* currentRunOwner()
	{
		return Element::runningElement.empty() ? nullptr : Element::runningElement.back().get();
	}
	static void updateGoodsCooldownSurfaces(BottomMenu& bottom, GoodsMenu& bag)
	{
		static_cast<Element&>(bottom).onUpdate();
		static_cast<Element&>(bag).onUpdate();
	}
    static const auto& helpGeometry(const ControllerHelpOverlay& value) {return value.layout;}
    static const auto& helpValues(const ControllerHelpOverlay& value) {return value.display.values;}
    static auto helpImage(const ControllerHelpOverlay& value) {return value.controllerImage;}
    static bool helpAttempted(const ControllerHelpOverlay& value) {return value.controllerImageLoadAttempted;}
    static auto helpTextCounts(const ControllerHelpOverlay& value) {return std::make_pair(value.worldHelpTextTextures.size(),value.menuHelpTextTextures.size());}
    static void helpDraw(ControllerHelpOverlay& value) {value.drawSelf();}
    static void helpTheme(ControllerHelpOverlay& value,const ControllerPromptLabelTheme& theme) {value.labelTheme=theme;}
    static bool authoredHudState(GameManager& game,std::shared_ptr<ConfigDrivenPanel> owner,const std::string& page,
        int width,int height,int expectedLeft,int expectedWidth,const Rect& expectedPanel,const std::string& artifact,std::ostream& metrics)
    {
        bool ok=true;const auto verify=[&](bool value,const char* message)
        {if(!value){std::cerr<<"FAIL U3-B4 "<<page<<" "<<width<<"x"<<height<<": "<<message<<std::endl;ok=false;}};
        auto* engine=Engine::getInstance();setLogicalSize(width,height);
        resizeElementTree(*game.menu,width,height);
        if(page=="column") owner=game.menu->columnMenu?game.menu->columnMenu:game.menu->bottomMenu->columnMenu;
        if(!owner) return false;
        verify(owner->rect.x==expectedPanel.x&&owner->rect.y==expectedPanel.y&&owner->rect.w==expectedPanel.w&&owner->rect.h==expectedPanel.h,
            "actual instance window agrees with editor derived geometry after same-instance resize");
        const std::string role=page=="bottom"?"goodsItem1":page=="top"?"goodsBtn":"columnLife";
        const auto control=owner->getComponentByName<BaseComponent>(role);
        float sx=1,sy=1;int ox=0,oy=0;owner->getChildScaleFactor(sx,sy);owner->getChildLayoutOffset(ox,oy);
        verify(control&&control->rect.x==owner->rect.x+ox+int(expectedLeft*sx)&&control->rect.w==int(expectedWidth*sx),"saved relative component position/width follows real parent transform");
        if(!control) return false;
        const auto capture=[&]() {return make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));};
        const auto draw=[&]() {engine->renderClear(9,17,25,255);owner->visible=true;static_cast<Element&>(*owner).drawSelf();return capture();};
        if(page=="column")
        {
            const auto column=std::static_pointer_cast<ColumnMenu>(owner);
            if(const auto background=column->getComponentByName<TransImage>("image"))
            {
                auto media=IMP::loadImageForTime(background->impImage,0);
                verify(media&&background->alpha==72,"TransImage retains its fixed alpha and real resolved media");
                if(media)
                {
                    engine->renderClear(9,17,25,255);static_cast<Element&>(*background).drawSelf();const auto actual=capture();
                    engine->renderClear(9,17,25,255);engine->setImageAlpha(media,72);
                    if(background->stretch) engine->drawImage(media,nullptr,&background->rect);else engine->drawImage(media,background->rect.x,background->rect.y);
                    const auto expected=capture();bool equal=actual&&expected&&actual->format==expected->format&&actual->w==expected->w&&actual->h==expected->h;
                    if(equal) for(int y=0;y<actual->h;++y) equal=equal&&std::memcmp(static_cast<const char*>(actual->pixels)+y*actual->pitch,static_cast<const char*>(expected->pixels)+y*expected->pitch,actual->w*SDL_BYTESPERPIXEL(actual->format))==0;
                    verify(equal,"actual TransImage pixels retain alpha72 and the existing stretch/original-size drawing branch");
                }
            }
            for(int state:{0,50,100})
            {
                game.player->info.lifeMax=game.player->info.thewMax=game.player->info.manaMax=100;
                game.player->life=game.player->thew=game.player->mana=state;
                static_cast<Element&>(*column).onUpdate();
                verify(std::abs(column->columnLife->percent-state/100.0f)<0.0001f&&std::abs(column->columnMana->percent-state/100.0f)<0.0001f,"ColumnMenu refresh uses player values, never a saved percent");
                for(const auto& bar:{column->columnLife,column->columnMana,column->columnThew}) if(bar) bar->lagPercent=state==50?0.75f:state/100.0f;
                if(column->columnRage) verify(column->columnRage->visible==game.global.feature.rageSystem,"rage visibility stays feature-controlled");
                auto image=draw();
                for(const auto& definition:column->getComponentDefinitions()) if(definition.name=="columnLife")
                {
                    INIReader ini(definition.file);
                    if(ini.GetBoolean("Init","Horizontal",false))
                    {
                        const auto rect=column->columnLife->rect;const int filled=int(std::max(0,rect.w-2)*state/100.0f);
                        Uint8 r=0,g=0,b=0,a=0;const int x=rect.x+1+(filled?filled-1:0),y=rect.y+2;
                        const auto color=ini.GetColor("Init","FillColor",0xFF527D6A);
                        verify(image&&SDL_ReadSurfacePixel(image.get(),x,y,&r,&g,&b,&a)&&r==(state?int((color>>16)&255):42)&&g==(state?int((color>>8)&255):55)&&b==(state?int(color&255):46)&&a==255,
                            "real horizontal bar paints fill/empty RGB and forces opaque alpha");
                        if(state==50) verify(SDL_ReadSurfacePixel(image.get(),rect.x+1+filled,y,&r,&g,&b,&a)&&r==42&&g==55&&b==46,"half-filled bar clips at the actual inner width");
                    }
                    else
                    {
                        auto media=IMP::loadImageForTime(column->columnLife->impImage,0);int mw=0,mh=0;
                        verify(media&&engine->getImageSize(media,mw,mh)&&mw>0&&mh>0,"vertical bar uses real resolved media");
                        if(media&&state==50)
                        {
                            const auto bar=column->columnLife;
                            const auto barFrame=[&](float percent,float lag)
                            {engine->renderClear(9,17,25,255);bar->percent=percent;bar->lagPercent=lag;static_cast<Element&>(*bar).drawSelf();return capture();};
                            const auto empty=barFrame(0,0),full=barFrame(1,1),half=barFrame(0.5f,0.75f);
                            const int h=bar->stretch?bar->rect.h:mh,w=bar->stretch?bar->rect.w:mw;
                            const int fillTop=bar->rect.y+h-int(0.5f*h),lagTop=bar->rect.y+h-int(bar->lagPercent*h);
                            int filled=0,emptyPixels=0,lagPixels=0;bool cropCorrect=true;
                            for(int y=std::max(0,bar->rect.y);y<std::min(height,bar->rect.y+h);++y) for(int x=std::max(0,bar->rect.x);x<std::min(width,bar->rect.x+w);++x)
                            {
                                Uint8 er,eg,eb,ea,fr,fg,fb,fa,hr,hg,hb,ha;
                                if(!empty||!full||!half||!SDL_ReadSurfacePixel(empty.get(),x,y,&er,&eg,&eb,&ea)||!SDL_ReadSurfacePixel(full.get(),x,y,&fr,&fg,&fb,&fa)||!SDL_ReadSurfacePixel(half.get(),x,y,&hr,&hg,&hb,&ha)) {cropCorrect=false;continue;}
                                if(fr==er&&fg==eg&&fb==eb) continue;
                                if(y>=fillTop) {++filled;cropCorrect=cropCorrect&&hr==fr&&hg==fg&&hb==fb;}
                                else if(y<lagTop) {++emptyPixels;cropCorrect=cropCorrect&&hr==er&&hg==eg&&hb==eb;}
                                else if(hr!=er||hg!=eg||hb!=eb) ++lagPixels;
                            }
                            verify(cropCorrect&&filled>0&&emptyPixels>0&&lagPixels>0,"actual vertical image keeps the lower fill, transparent upper crop and visible lag segment");
                            bar->percent=0.5f;bar->lagPercent=0.75f;
                        }
                    }
                }
                if(auto label=column->getComponentByName<Label>("valueLife"))
                    verify(label->getStr().find(std::to_string(state))!=std::string::npos,"bound value label displays current player data with its preserved format");
                if(image&&!artifact.empty()) {const auto p=std::filesystem::u8path(artifact);verify(IMG_SavePNG(image.get(),(p.parent_path()/(p.stem().u8string()+"-"+std::to_string(state)+".png")).u8string().c_str()),"save actual state-bar software frame");}
            }
        }
        else
        {
            auto image=draw();if(image&&!artifact.empty()) verify(IMG_SavePNG(image.get(),artifact.c_str()),"save actual top/bottom software frame");
        }
        if(page=="top"||(page=="bottom"&&game.menu->bottomMenu->goodsBtn))
        {
            auto button=owner->getComponentByName<CheckBox>("goodsBtn");game.menu->goodsMenu->visible=false;
            verify(clickControl(*owner,button,false)&&game.menu->goodsMenu->visible,"real pointer at authored checkbox follows its existing goods-menu action");
            game.menu->toggleGoodsView();
        }
        if(page=="bottom")
        {
            auto bottom=game.menu->bottomMenu;
            for(int index:{0,2}) verify(bottom->goodsItem[index]&&bottom->goodsItem[index]->dragIndex==game.goodsManager.bottomIndex(index)&&bottom->goodsItem[index]->dragType==dtGoods,"fixed three goods quick slots retain manager index domain");
            for(int index:{0,4}) verify(bottom->magicItem[index]&&bottom->magicItem[index]->dragIndex==game.magicManager.bottomIndex(index)&&bottom->magicItem[index]->dragType==dtMagic,"fixed five magic quick slots retain manager index domain");
            verify(bottom->focusControllerGoodsQuick()&&bottom->focusControllerElement(bottom->goodsItem[2])&&bottom->controllerFocusedElement()==bottom->goodsItem[2],"spatial goods endpoint is focusable after layout changes");
            verify(bottom->focusControllerMagicQuick()&&bottom->focusControllerElement(bottom->magicItem[4])&&bottom->controllerFocusedElement()==bottom->magicItem[4],"spatial magic endpoint is focusable after layout changes");
            const int goodIndex=game.goodsManager.bottomIndex(0);auto& entry=game.goodsManager.goodsList[goodIndex];
            game.goodsManager.goodsList[game.goodsManager.bottomIndex(2)].clear();
            entry.iniFile="u3-b4-test-drug.ini";entry.number=3;entry.goods=std::make_shared<Goods>();entry.goods->kind=gkDrug;entry.goods->life=1;entry.goods->icon="asf/ui/qingyu/panel.png";entry.goods->name="HUD software fixture";
            game.player->info.lifeMax=100;game.player->life=50;bottom->updateGoodsItem();
            verify(bottom->goodsItem[0]->impImage!=nullptr,"quick item gets the actual icon through Goods::createGoodsIcon");
            verify(bottom->goodsItem[0]->getStr()=="3","quick quantity is filled from the manager");
            bottom->focusControllerGoodsQuick();bottom->focusControllerElement(bottom->goodsItem[0]);bottom->handleUIAction(UIAction::Confirm);
            verify(entry.number==2,"software primary quick action uses the mapped goods item");
            verify(dragStorageControl(*bottom,bottom->goodsItem[0],bottom->goodsItem[2])&&game.goodsManager.goodsList[game.goodsManager.bottomIndex(2)].number==2&&!game.goodsManager.goodsListExists(goodIndex),"real pointer drag moves goods between authored quick slots and accepts an empty target");
            bottom->deactivateControllerFocus();
            auto& magic=game.magicManager.magicList[game.magicManager.bottomIndex(0)];magic.iniFile="u3-b4-test-magic.ini";magic.level=1;magic.magic=std::make_shared<Magic>();magic.magic->name="HUD software spell";magic.magic->icon="asf/ui/qingyu/panel.png";
            magic.magic->coldMilliSeconds=10000;magic.remainColdMilliseconds=5000;
            bottom->updateMagicItem();
            verify(bottom->magicItem[0]->impImage&&std::abs(bottom->magicItem[0]->cooldownFraction-0.5f)<0.0001f&&bottom->magicItem[0]->getStr()=="5","real quick magic icon and cooldown use the mapped manager record");
            if(!artifact.empty()) {const auto p=std::filesystem::u8path(artifact);auto occupied=draw();verify(occupied&&IMG_SavePNG(occupied.get(),(p.parent_path()/(p.stem().u8string()+"-occupied.png")).u8string().c_str()),"save real occupied quick-slot/cooldown frame");}
            game.player->magicIndex=-1;bottom->focusControllerMagicQuick();bottom->focusControllerElement(bottom->magicItem[0]);bottom->handleUIAction(UIAction::Confirm);
            verify(game.global.feature.qingyuUi?game.menu->magicMenu->isShowingDetails():(!game.menu->magicMenu->isShowingDetails()&&game.player->magicIndex==-1),"quick magic Confirm retains the existing Qingyu-details/original-no-primary semantics");
            game.menu->clearMenu();
            verify(game.menu->adoptControllerPointerFocus(bottom,bottom->magicItem[0]),"production HUD focus adoption registers the authored quick-magic owner");
            verify(game.menu->handleUIAction(UIAction::Secondary)&&game.menu->controllerTransfers().hasSource(),"software secondary starts the existing quick-magic transfer");
            verify(game.menu->handleUIAction(UIAction::Cancel)&&!game.menu->controllerTransfers().hasSource()&&game.magicManager.magicListExists(game.magicManager.bottomIndex(0)),"MenuController cancel clears the transfer source without losing the quick skill");
            game.menu->cancelControllerInteraction();
        }
        metrics<<page<<'\t'<<width<<'\t'<<height<<'\t'<<owner->rect.x<<'\t'<<owner->rect.y<<'\t'<<owner->rect.w<<'\t'<<owner->rect.h<<'\t'<<control->rect.x<<'\t'<<control->rect.w<<'\n';
        return ok;
    }
    static bool noticeFontEquals(const SystemNotice& notice,const std::string& bytes)
    {
        return notice.fontData&&notice.fontLength==bytes.size()&&std::equal(bytes.begin(),bytes.end(),notice.fontData.get());
    }
    static bool noticeHasText(const SystemNotice& notice) {return notice.textImage!=nullptr;}
    static void drawNoticeOnly(SystemNotice& notice) {notice.drawSelf();}
    static bool authoredNoticeState(const std::shared_ptr<SystemNotice>& notice,bool script,int font,bool custom,
        bool client,bool positioned,int width,int height,const std::string& artifact,std::ostream& metrics)
    {
        bool ok=true;
        const auto verify=[&](bool value,const char* message)
        {if(!value) {std::cerr<<"FAIL U3-B3 authored "<<width<<"x"<<height<<": "<<message<<std::endl;ok=false;}};
        auto* engine=Engine::getInstance();
        const auto oldMessage=notice->currentMessage;
        std::vector<std::tuple<std::string,UTime,UTime>> times;
        for(const auto& message:notice->messages) times.emplace_back(message.text,message.beginTime,message.duration);
        setLogicalSize(width,height);resizeElementTree(*notice,width,height);
        std::vector<std::tuple<std::string,UTime,UTime>> resizedTimes;
        for(const auto& message:notice->messages) resizedTimes.emplace_back(message.text,message.beginTime,message.duration);
        verify(oldMessage==notice->currentMessage&&times==resizedTimes,"same-instance resize preserves message content and deadlines");
        const auto& layout=notice->displayLayout;
        verify(layout.font==font&&layout.padding==(custom?23:14)&&layout.lineGap==(script&&custom?6:3),"actual editor font, padding and gap reach SystemNotice");
        if(custom)
        {
            const Rect expected=client?Rect{0,0,width,height}:positioned?Rect{31,47,380,90}:Rect{width/2-190-7,height/2-45+11,380,90};
            verify(notice->rect.x==expected.x&&notice->rect.y==expected.y&&notice->rect.w==expected.w&&notice->rect.h==expected.h,
                "authored alClient, centered offsets or explicit positions use real Panel alignment");
            verify(layout.contentWidth()==expected.w-46,"final aligned width is used before text wrapping");
        }
        verify(notice->children.empty()&&!notice->needEvents&&!notice->coverMouse&&notice->getPriority()==epMax,"configuration adds no child, focus, input capture or priority change");
        const auto capture=[&]() {return make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));};
        const auto equal=[](const _shared_surface& first,const _shared_surface& second,const Rect& area)
        {
            if(!first||!second) return false;
            for(int y=std::max(0,area.y);y<std::min(first->h,area.y+area.h);++y)
                for(int x=std::max(0,area.x);x<std::min(first->w,area.x+area.w);++x)
                {
                    Uint8 ar,ag,ab,aa,br,bg,bb,ba;
                    if(!SDL_ReadSurfacePixel(first.get(),x,y,&ar,&ag,&ab,&aa)||!SDL_ReadSurfacePixel(second.get(),x,y,&br,&bg,&bb,&ba)||ar!=br||ag!=bg||ab!=bb||aa!=ba) return false;
                }
            return true;
        };
        notice->dismiss();notice->showMessage("",60000);
        engine->renderClear(9,17,25,255);notice->drawSelf();const auto background=capture();
        engine->renderClear(9,17,25,255);
        if(!script)
        {
            const auto rectangle=notice->rect;
            engine->fillRect(rectangle.x,rectangle.y,rectangle.w,rectangle.h,custom?20:24,custom?60:27,custom?100:32,custom?128:232);
            engine->fillRect(rectangle.x,rectangle.y,rectangle.w,1,custom?255:154,custom?0:162,custom?0:174,custom?64:255);
            engine->fillRect(rectangle.x,rectangle.y+rectangle.h-1,rectangle.w,1,custom?0:82,custom?0:88,custom?255:98,custom?200:255);
        }
        verify(equal(background,capture(),{0,0,width,height}),"actual single background/border alpha or script transparency equals explicit pixel oracle");
        for(const bool colored:{false,true})
        {
            notice->dismiss();
            if(script)
            {
                notice->showMessage(colored?"<color=Red>RED":"FIRST",60000);
                std::string longText;for(int index=0;index<1000;++index) longText+=u8"江湖";
                notice->showMessage(longText,120000);notice->showMessage("END",90000);
            }
            else notice->showMessage(colored?u8"系统：<color=Red>彩色<color=Default>通知":u8"系统：中文通知换行与居中。",60000);
            engine->renderClear(9,17,25,255);notice->drawSelf();auto actual=capture();
            const auto cached=notice->textImage;notice->onUpdate();notice->drawSelf();
            verify(cached&&cached==notice->textImage,"unchanged update/draw reuses the actual cached texture");
            int textWidth=0,textHeight=0;verify(engine->getImageSize(cached,textWidth,textHeight),"configured text is actually rasterized");
            const auto expectedColor=custom?0xFF339966u:0xFFF4F4F4u;
            if(script)
            {
                const int lineHeight=font+(custom?6:3),visible=notice->rect.h/lineHeight;
                verify(textHeight==visible*lineHeight,"long script keeps only its visible bottom-line budget");
                auto last=engine->createTextWithFontData(notice->fontData.get(),notice->fontLength,"END",font,expectedColor,0);
                int lastWidth=0,lastHeight=0;verify(engine->getImageSize(last,lastWidth,lastHeight),"independent final-marker glyph rasterizes");
                // Script glyphs are first composed into a transparent text texture, then blended over the scene.
                if(engine->beginDrawTalk(lastWidth,lineHeight)) {engine->drawImage(last,0,0);last=engine->endDrawTalk();}
                engine->renderClear(9,17,25,255);engine->drawImage(last,notice->rect.x,notice->rect.y+notice->rect.h-lineHeight);
                verify(equal(actual,capture(),{notice->rect.x,notice->rect.y+notice->rect.h-lineHeight,lastWidth,lineHeight}),"actual final line is END at left/bottom, with default color restored after an unclosed red message");
            }
            else if(!colored)
            {
                auto text=engine->createTextWithFontData(notice->fontData.get(),notice->fontLength,notice->currentMessage,font,expectedColor,std::max(1,notice->rect.w-2*(custom?23:14)));
                // The plain-notice path must keep the existing engine font measurement and centering.
                engine->renderClear(9,17,25,255);
                const auto rectangle=notice->rect;
                engine->fillRect(rectangle.x,rectangle.y,rectangle.w,rectangle.h,custom?20:24,custom?60:27,custom?100:32,custom?128:232);
                engine->fillRect(rectangle.x,rectangle.y,rectangle.w,1,custom?255:154,custom?0:162,custom?0:174,custom?64:255);
                engine->fillRect(rectangle.x,rectangle.y+rectangle.h-1,rectangle.w,1,custom?0:82,custom?0:88,custom?255:98,custom?200:255);
                engine->drawImage(text,rectangle.x+(rectangle.w-textWidth)/2,rectangle.y+(rectangle.h-textHeight)/2);
                verify(equal(actual,capture(),{0,0,width,height}),"plain authored notice equals the original measured-and-centered engine text path");
            }
            if(!artifact.empty()&&actual)
            {
                const auto path=std::filesystem::u8path(artifact);
                verify(IMG_SavePNG(actual.get(),(path.parent_path()/(path.stem().u8string()+(colored?"-color.png":"-plain.png"))).u8string().c_str()),"save authored notice software frame");
            }
        }
        auto root=std::make_shared<Element>();root->rect={0,0,width,height};
        auto button=std::make_shared<Button>();button->rect={std::max(0,notice->rect.x),std::max(0,notice->rect.y),40,20};button->visible=button->activated=true;
        auto* previousParent=notice->parent;root->addChild(button);root->addChild(notice);
        for(const bool touch:{false,true}) {button->result=erNone;verify(clickControl(*root,button,touch)&&(button->getResult()&erClick),"software mouse and touch pass through the authored notice to a real button");}
        for(const auto action:{UIAction::Confirm,UIAction::Cancel,UIAction::NavigateDown}) verify(!notice->handleUIAction(action),"authored notice leaves controller actions unhandled");
        root->removeAllChild();if(previousParent) previousParent->addChild(notice);
        metrics<<script<<'\t'<<width<<'\t'<<height<<'\t'<<font<<'\t'<<layout.padding<<'\t'<<layout.lineGap<<'\t'<<notice->rect.x<<'\t'<<notice->rect.y<<'\t'<<notice->rect.w<<'\t'<<notice->rect.h<<'\n';
        return ok;
    }
    static bool noticeLifetimes(SystemNotice& notice,bool script)
    {
        notice.dismiss();notice.setTime(100);
        if(script)
        {
            notice.showMessage("A",100);notice.showMessage("B",200);notice.setTime(201);notice.onUpdate();
            if(notice.messages.size()!=1||notice.currentMessage!="B") return false;
            notice.setTime(50);notice.onUpdate();if(notice.messages.front().beginTime!=50) return false;
            notice.setTime(251);notice.onUpdate();if(notice.visible||!notice.messages.empty()) return false;
            for(int index=0;index<16;++index) notice.showMessage(std::to_string(index),60000);
            if(notice.messages.size()!=15||notice.messages.front().text!="1") return false;
        }
        else
        {
            notice.showMessage("old");notice.showMessage("replacement");notice.setTime(7100);notice.onUpdate();
            if(!notice.visible||notice.currentMessage!="replacement") return false;
            notice.setTime(7101);notice.onUpdate();if(notice.visible) return false;
        }
        notice.dismiss();return !notice.visible&&notice.currentMessage.empty()&&notice.messages.empty()&&!notice.textImage;
    }
	static bool conversationTemplateStyles(ChooseMenu& menu)
	{
		bool ok=true;
		const auto verify=[&](bool value,const char* message) { if(!value) {std::cerr<<"FAIL U3-B1: "<<message<<std::endl;ok=false;} };
		std::vector<std::string> options(7,u8"继续旅行");std::vector<bool> visible(options.size(),true);visible[1]=false;
		verify(prepareOrdinaryChoice(menu,u8"请选择",options,visible),"prepare real choice list");
		const int font=menu.selectA?menu.selectA->getFontSize():-1;
		verify(menu.choiceButtons.size()>=3,"choice fixture reaches third displayed item");
		for(size_t i=0;i<menu.choiceButtons.size();++i)
		{
			verify(menu.choiceButtons[i]->getFontSize()==(i==1?menu.selectB->getFontSize():font),"third and subsequent buttons use actual selectA definition");
			verify(menu.choiceButtons[i]->index!=1,"hidden original index is absent");
		}
		options.assign(50,u8"中文长选项，需要自动换行并且保留脚本原始下标，以便核对跨页的模板引用。");visible.assign(options.size(),true);
		verify(prepareOrdinaryChoice(menu,u8"分页说明",options,visible)&&menu.currentPageCount>1,"real long choices create pages");
		verify(menu.nextPageButton&&menu.nextPageButton->getFontSize()==font,"page navigation uses actual selectA definition");
		menu.changePage(1);
		for(size_t i=2;i<menu.choiceButtons.size();++i) verify(menu.choiceButtons[i]->getFontSize()==font,"cross-page buttons retain actual template");
		verify(prepareMultipleChoice(menu,u8"多选",options,visible,2,2),"multiple selection keeps its existing preparation path");
		verify(menu.multipleConfirmButton&&menu.multipleClearButton&&menu.multipleConfirmButton->getFontSize()==font&&menu.multipleClearButton->getFontSize()==font,
			"multiple confirm and clear use actual selectA definition");
		return ok;
	}
	static bool clickAuthoredMusicTrack(Option& option)
	{
		auto slider = option.music;
		if (!slider || !slider->slideBtn || slider->lineSize <= 0 || slider->slideEnd <= slider->slideBegin) return false;
		slider->setPosition(slider->min);
		option.onUpdate();
		const int coordinate = slider->slideBegin + (slider->slideEnd - slider->slideBegin) * 3 / 4;
		// Legacy handles can extend beyond the track; inject inside their shared hit area.
		const int x = slider->style == ssHorizontal ? coordinate : std::max(slider->rect.x, slider->slideBtn->rect.x) + std::min(slider->rect.w, slider->slideBtn->rect.w) / 2;
		const int y = slider->style == ssVertical ? coordinate : std::max(slider->rect.y, slider->slideBtn->rect.y) + std::min(slider->rect.h, slider->slideBtn->rect.h) / 2;
		auto engine = Engine::getInstance();
		engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
		engine->pushEvent(AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, x, y, false));
		option.allHandleEvents(); option.onUpdate();
		engine->pushEvent(AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, x, y, false));
		option.allHandleEvents(); option.onUpdate();
		const int expected = std::min(slider->max, slider->min + slider->pageSize / slider->lineSize);
		return engine->getEventCount() == 0 && slider->position == expected && expected > slider->min
			&& std::abs(Config::getMusicVolume() - float(expected - slider->min) / (slider->max - slider->min)) < 0.001f;
	}
	static bool authoredConversationState(ConfigDrivenPanel& owner,bool choice,int width,int height,const std::string& artifact,const std::string& directPortrait)
	{
		bool ok=true;
		const auto verify=[&](bool value,const char* message) {if(!value) {std::cerr<<"FAIL U3-B1 authored "<<width<<"x"<<height<<": "<<message<<std::endl;ok=false;}};
		const bool activeDialogue=!choice&&owner.isRunLoopActive();const int oldIndex=owner.index;
		setLogicalSize(width,height);resizeElementTree(owner,width,height);owner.visible=true;
		if(activeDialogue) verify(owner.index==oldIndex,"window-size change preserves the active dialogue page index");
		auto* engine=Engine::getInstance();
		const auto click=[&](ChooseMenu& menu,const Rect& rectangle)
		{
			const int x=rectangle.x+rectangle.w/2,y=rectangle.y+rectangle.h/2;
			engine->pushEvent(AEvent(ET_MOUSEMOTION,TOUCH_MOUSEID,x,y,false));engine->pushEvent(AEvent(ET_MOUSEDOWN,MBC_MOUSE_LEFT,x,y,false));
			menu.allHandleEvents();menu.onEvent();engine->pushEvent(AEvent(ET_MOUSEUP,MBC_MOUSE_LEFT,x,y,false));menu.allHandleEvents();menu.onEvent();
			verify(engine->getEventCount()==0,"software pointer press/release traverses the event queue");
		};
		Rect ink{};
		if(choice)
		{
			auto& menu=static_cast<ChooseMenu&>(owner);
			verify(conversationTemplateStyles(menu),"actual authored template governs all dynamic button kinds after resize");
			ChooseMenu::SelectionConfiguration ordinary;ordinary.message=u8"普通选择";ordinary.options={u8"继续",u8"返回"};ordinary.alignToDialog=true;
			verify(menu.prepareSelection(ordinary)&&menu.choiceButtons.size()==2,"ordinary two-choice presentation uses its production preparation");
			if(!menu.choiceButtons.empty()) {click(menu,menu.choiceButtons.front()->rect);verify(menu.getSelection()==0,"ordinary two-choice actual pointer hit");}
			std::vector<std::string> options(7,u8"继续旅程");std::vector<bool> visible(options.size(),true);visible[1]=false;
			verify(prepareOrdinaryChoice(menu,u8"请选择",options,visible),"prepare authored ordinary list");
			verify(menu.selectA&&menu.selectA->getFontSize()==27,"production editor font reaches real selectA");
			if(menu.choiceButtons.size()>2) ink=menu.choiceButtons[2]->rect;
			engine->renderClear(0,0,0,255);menu.drawAll();
			auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));int green=0;
			if(pixels) for(int y=std::max(0,ink.y);y<std::min(pixels->h,ink.y+ink.h);++y) for(int x=std::max(0,ink.x);x<std::min(pixels->w,ink.x+ink.w);++x)
			{Uint8 r=0,g=0,b=0,a=0;if(SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a)&&g>r+20&&g>b+20) ++green;}
			verify(green>10,"third option actually draws the authored normal color instead of legacy red");
			if(!artifact.empty()&&pixels) verify(IMG_SavePNG(pixels.get(),artifact.c_str()),"authored choice software frame saved");
			if(!menu.choiceButtons.empty()) {click(menu,menu.choiceButtons.front()->rect);verify(menu.getSelection()==0&&!menu.isInSelecting,"real list pointer hit returns the original visible index");}
			verify(prepareOrdinaryChoice(menu,u8"控制器",options,visible),"restore list for software controller actions");
			menu.handleUIAction(UIAction::NavigateDown);menu.handleUIAction(UIAction::Confirm);
			verify(menu.getSelection()==2,"software controller skips the hidden original index");
			std::vector<std::string> longOptions(50,u8"长中文选项，用于分页、末页边界以及翻页后过期命中的软件回归。");visible.assign(longOptions.size(),true);
			verify(prepareOrdinaryChoice(menu,u8"长选项分页",longOptions,visible)&&menu.currentPageCount>1,"long authored list paginates");
			if(menu.nextPageButton) {click(menu,menu.nextPageButton->rect);verify(menu.currentPageIndex==1,"real pointer opens the next computed page");}
			if(!menu.choiceButtons.empty())
			{
				const Rect old=menu.choiceButtons.front()->rect;const int x=old.x+old.w/2,y=old.y+old.h/2;
				engine->pushEvent(AEvent(ET_MOUSEMOTION,TOUCH_MOUSEID,x,y,false));engine->pushEvent(AEvent(ET_MOUSEDOWN,MBC_MOUSE_LEFT,x,y,false));menu.allHandleEvents();
				menu.changePage(1);engine->pushEvent(AEvent(ET_MOUSEUP,MBC_MOUSE_LEFT,x,y,false));menu.allHandleEvents();menu.onEvent();
				verify(menu.getSelection()==-1&&menu.isInSelecting,"page change cancels the old pointer transaction");
			}
			menu.changePage(100000);verify(menu.currentPageIndex==menu.currentPageCount-1&&menu.nextPageButton&&!menu.nextPageButton->activated,"final page disables its next control");
			visible.assign(options.size(),true);visible[1]=false;
			verify(prepareMultipleChoice(menu,u8"多选",options,visible,2,2),"authored multiple choice prepares");
			if(menu.choiceButtons.size()>=2&&menu.multipleClearButton&&menu.multipleConfirmButton)
			{
				if(!artifact.empty()) {engine->renderClear(0,0,0,255);menu.drawAll();auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));const auto path=std::filesystem::u8path(artifact);verify(pixels&&IMG_SavePNG(pixels.get(),(path.parent_path()/(path.stem().u8string()+"-multiple.png")).u8string().c_str()),"multiple footer software frame");}
				click(menu,menu.choiceButtons[0]->rect);click(menu,menu.multipleClearButton->rect);verify(menu.getMultipleSelection().empty(),"real clear control clears the existing multiple selection");
				click(menu,menu.choiceButtons[0]->rect);click(menu,menu.choiceButtons[1]->rect);click(menu,menu.multipleConfirmButton->rect);
				verify(menu.getMultipleSelection()==std::vector<int>({0,2}),"real multiple confirm retains original script indices");
			}
			for(int side:{0,1})
			{
				ChooseMenu::SelectionConfiguration configuration;configuration.message=u8"包含姓名与头像的选择";configuration.options=options;configuration.visibleOptions=visible;configuration.choosePlus=true;configuration.speakerName=u8"示例人物";configuration.dialogPosition=side;
				configuration.portraitFileName=directPortrait;
				INIReader heads("ini/ui/dialog/headfile.ini");for(int i=0;i<32&&configuration.portraitFileName.empty();++i) configuration.portraitFileName=heads.Get("PORTRAIT",std::to_string(i),"");
				verify(menu.prepareSelection(configuration)&&menu.speakerLabel&&menu.speakerLabel->visible,"ChoosePlus speaker state uses the existing layout");
				verify(!menu.portraitImage||configuration.portraitFileName.empty()||menu.portraitImage->impImage!=nullptr,"ChoosePlus uses actual mapped portrait media");
				if(!artifact.empty()) {engine->renderClear(0,0,0,255);menu.drawAll();auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));const auto path=std::filesystem::u8path(artifact);verify(pixels&&IMG_SavePNG(pixels.get(),(path.parent_path()/(path.stem().u8string()+"-plus-"+std::to_string(side)+".png")).u8string().c_str()),"ChoosePlus left/right software frame");}
			}
		}
		else
		{
			auto& dialog=static_cast<Dialog&>(owner);auto label=dialog.getComponentByName<TalkLabel>("label");
			if(!label) return false;
			verify(label->fontSize==22&&label->color==0xFF334466,"production editor dialog font and default color reach TalkLabel");
			std::string text;for(int i=0;i<200;++i) text+=u8"江湖";
			const auto pages=label->splitTalkString(text);verify(pages.size()>1&&pages.front().talkChar.size()==51,"authored line and character counts control pagination");
			std::string portrait=directPortrait;for(int i=0;i<32&&portrait.empty();++i) portrait=dialog.getHeadName(i);
			verify(!portrait.empty(),"dialog fixture has an actual script portrait");
			for(int side:{0,1,2})
			{
				dialog.setHead1(side==1?portrait:"");if(side==2) dialog.setHead2(portrait);
				dialog.setRunning(true);dialog.setTalkStr(text);verify(!label->isPageComplete(),"new page starts typing");
				if(side>0) {const auto head=dialog.getComponentByName<ImageContainer>(side==1?"head1":"head2");verify(head&&head->impImage!=nullptr,"left/right dialog state loads actual mapped portrait media");}
				const int index=dialog.index;verify(dialog.handleUIAction(UIAction::Cancel)&&dialog.index==index,"controller cancellation does not skip story state");
				dialog.handleUIAction(UIAction::Confirm);verify(label->isPageComplete()&&dialog.index==index,"first confirmation only completes typing");
				verify(label->rect.y+2*26+22<=label->rect.y+label->rect.h,"authored last row fits the actual dialog body");
				engine->renderClear(0,0,0,255);dialog.drawAll();auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));
				int blue=0;const int last=label->rect.y+2*26;
				if(pixels) for(int y=std::max(0,last);y<std::min(pixels->h,last+22);++y) for(int x=std::max(0,label->rect.x);x<std::min(pixels->w,label->rect.x+label->rect.w);++x)
				{Uint8 r=0,g=0,b=0,a=0;if(SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a)&&b>g+10&&g>r+5) ++blue;}
				verify(blue>10,"real authored dialog draws its last row with the configured color");
				if(!artifact.empty()&&pixels) {const auto path=std::filesystem::u8path(artifact);verify(IMG_SavePNG(pixels.get(),(path.parent_path()/std::filesystem::u8path(path.stem().u8string()+"-"+std::to_string(side)+".png")).u8string().c_str()),"dialog portrait state software frame saved");}
				dialog.handleUIAction(UIAction::Confirm);verify(dialog.index==index+1&&!label->isPageComplete(),"next confirmation advances exactly one page");
			}
			dialog.setRunning(true);dialog.setTalkStr(u8"结束");dialog.handleUIAction(UIAction::Confirm);dialog.handleUIAction(UIAction::Confirm);
			verify(!dialog.isRunLoopActive(),"completed last dialog page exits through the existing confirmation path");
			dialog.setRunning(true);dialog.setTalkStr(text);dialog.handleUIAction(UIAction::Confirm);dialog.handleUIAction(UIAction::Confirm);
			const int before=dialog.index;resizeElementTree(dialog,width,height);
			const auto restored=dialog.getComponentByName<TalkLabel>("label");
			const auto restoredHead=dialog.getComponentByName<ImageContainer>("head2");
			verify(dialog.index==before&&restored&&!restored->isPageComplete()&&restoredHead&&restoredHead->impImage!=nullptr,"resize restores active dialog page and portrait through production reload");
		}
		return ok;
	}


    static bool authoredPassiveState(GameManager& game,const std::shared_ptr<ConfigDrivenPanel>& owner,bool message,
        int width,int height,const std::string& artifact,std::ostream* metrics,const std::string& pack)
    {
        bool ok=true;
        const auto verify=[&](bool value,const char* note) {if(!value) {std::cerr<<"FAIL U3-B2: "<<note<<" "<<pack<<" "<<width<<"x"<<height<<std::endl;ok=false;}};
        auto* engine=Engine::getInstance();setLogicalSize(width,height);
        std::string savedMessage;UTime savedBegin=0;
        if(message) {const auto box=std::static_pointer_cast<MsgBox>(owner);savedMessage=box->currentMessage;savedBegin=box->beginTime;}
        resizeElementTree(*game.menu->bottomMenu,width,height);resizeElementTree(*game.menu->timerMenu,width,height);resizeElementTree(*owner,width,height);
        if(message&&!savedMessage.empty()) {const auto box=std::static_pointer_cast<MsgBox>(owner);verify(box->currentMessage==savedMessage&&box->beginTime==savedBegin,"resize preserves message contents and start time");}
        const Rect base=owner->rect;
        auto label=owner->getComponentByName<Label>(message?"label":"timeLabel");
        verify(label&&label->fontSize==22&&label->color==0xFF229944&&label->minimumFontSize==8,"authored font/color/minimum reaches the actual label");
        if(!label) return false;
        verify(!owner->coverMouse&&!owner->needEvents&&!label->coverMouse,"passive surfaces retain production input policy");
        if(owner->impImage)
        {
            engine->renderClear(0,0,0,255);owner->onDraw();
            auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));int backgroundInk=0;
            if(pixels) for(int y=std::max(0,owner->rect.y);y<std::min(pixels->h,owner->rect.y+owner->rect.h);++y)
                for(int x=std::max(0,owner->rect.x);x<std::min(pixels->w,owner->rect.x+owner->rect.w);++x)
                {Uint8 r=0,g=0,b=0,a=0;if(SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a)&&(r||g||b)) ++backgroundInk;}
            verify(backgroundInk>4,"actual authored window image paints software pixels");
            if(pixels&&!artifact.empty()) {const auto file=std::filesystem::u8path(artifact);verify(IMG_SavePNG(pixels.get(),(file.parent_path()/(file.stem().u8string()+"-window.png")).u8string().c_str()),"passive window PNG saved");}
        }
        const auto update=[](Element& element) {element.onUpdate();};
        const auto capture=[&](const std::string& suffix,bool red)
        {
            engine->renderClear(0,0,0,255);owner->drawAll();
            auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));int ink=0;
            if(pixels) for(int y=std::max(0,label->rect.y);y<std::min(pixels->h,label->rect.y+label->rect.h);++y)
                for(int x=std::max(0,label->rect.x);x<std::min(pixels->w,label->rect.x+label->rect.w);++x)
                {Uint8 r=0,g=0,b=0,a=0;if(SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a)&&(red?r>220&&g<40&&b<40:g>r+20&&g>b+20)) ++ink;}
            verify(ink>4,red?"color tags draw actual red glyphs":"actual text glyphs use authored color");
            if(pixels&&!artifact.empty()) {const auto file=std::filesystem::u8path(artifact);verify(IMG_SavePNG(pixels.get(),(file.parent_path()/(file.stem().u8string()+suffix+".png")).u8string().c_str()),"passive software PNG saved");}
        };
        if(message)
        {
            const auto box=std::static_pointer_cast<MsgBox>(owner);
            verify(label->autoNextLine&&label->autoShrink,"MsgBox forces wrapping/shrink regardless of saved flags");
            const auto showSample = [&](const std::string& text)
            {
                box->setTime(box->beginTime + box->showinUTime + 1);
                update(*box);
                box->showMessage(text, 60000);
            };
            for(int state=0;state<3;++state)
            {
                game.timerStarted=state>0;game.timerHidden=state==2;game.timerSeconds=61;update(*game.menu->timerMenu);
                showSample(u8"获得物品，已放入包裹。");update(*box);
                const auto timer=game.menu->timerMenu;const auto bottom=game.menu->bottomMenu;
                const bool intersects=base.x<timer->rect.x+timer->rect.w&&timer->rect.x<base.x+base.w
                    &&base.y<timer->rect.y+timer->rect.h&&timer->rect.y<base.y+base.h;
                const int expected=game.global.feature.qingyuUi&&state==1&&intersects?bottom->rect.y-base.h-12:base.y;
                verify(box->rect.y==expected,"actual Qingyu overlap/hidden/nonoverlap position follows bottom and timer");
                if(metrics) *metrics<<pack<<'\t'<<"message"<<'\t'<<width<<'\t'<<height<<'\t'<<state<<'\t'<<base.x<<'\t'<<base.y<<'\t'<<box->rect.x<<'\t'<<box->rect.y<<'\t'<<intersects<<'\n';
                if(state==1) capture("-visible-timer",false);
            }
            std::string longText;for(int i=0;i<48;++i) longText+=u8"江";
            showSample(longText);verify(label->getRenderedTextHeight()<=label->rect.h,"long message wraps and shrinks into its real text area");capture("-long",false);
            showSample(u8"普通消息<color=Red>红色文字<color=Default>");capture("-color",true);
            const auto before=box->beginTime;resizeElementTree(*box,width,height);
            label=box->getComponentByName<Label>("label");verify(box->beginTime==before&&box->currentMessage==u8"普通消息<color=Red>红色文字<color=Default>"&&label->getStr()==box->currentMessage,"same-instance reload restores tagged message");
            update(*box);
        }
        else
        {
            const auto timer=std::static_pointer_cast<TimerMenu>(owner);
            for(const auto& value:std::vector<std::pair<int,std::string>>{{61,u8"01分01秒"},{60,u8"01分00秒"},{0,u8"00分00秒"},{6001,u8"100分01秒"}})
            {
                game.timerStarted=true;game.timerHidden=false;game.timerSeconds=value.first;update(*timer);
                verify(timer->visible&&label->getStr()==value.second,"real timer preserves minute/second formatting without hours");
                if(value.first==61||value.first==6001) capture("-"+std::to_string(value.first),false);
            }
            game.timerHidden=true;update(*timer);verify(!timer->visible,"hidden timer does not render");
            game.timerStarted=false;game.timerHidden=false;update(*timer);verify(!timer->visible,"stopped timer does not render");
            game.timerStarted=true;game.timerSeconds=61;resizeElementTree(*timer,width,height);update(*timer);
            label=timer->getComponentByName<Label>("timeLabel");verify(timer->visible&&label&&label->getStr()==u8"01分01秒","resize refresh uses the existing timer state");
        }
        for(const auto action:{UIAction::Confirm,UIAction::Cancel,UIAction::NavigateDown}) verify(!owner->handleUIAction(action),"passive surface does not consume software controller actions");
        auto root=std::make_shared<Element>();root->rect={0,0,width,height};
        auto button=std::make_shared<Button>();button->rect=owner->rect;button->visible=button->activated=true;
        root->addChild(button);root->addChild(owner);
        for(const bool touch:{false,true})
        {
            button->result=erNone;verify(clickControl(*root,button,touch)&&(button->getResult()&erClick),"mouse/touch pass through the actual overlay to a real underlay button");
        }
        root->removeAllChild();
        return ok;
    }
	static bool pressAuthoredTitleButton(Title& title, const PElement& control)
	{
		if (!control) return false;
		auto engine = Engine::getInstance(); title.result = erNone; title.setRunning(true);
		const int x = control->rect.x + control->rect.w / 2, y = control->rect.y + control->rect.h / 2;
		engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
		engine->pushEvent(AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, x, y, false));
		title.allHandleEvents();
		const bool pressed = control->touchingDownID == TOUCH_MOUSEID && engine->getEventCount() == 0;
		engine->pushEvent(AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, -1, -1, false));
		title.allHandleEvents();
		return pressed && title.result == erNone;
	}

	static bool clickControl(Element& owner, const PElement& control, bool touch, int mouseButton = MBC_MOUSE_LEFT)
	{
		Engine* engine = Engine::getInstance();
		if (!control || !control->visible || !control->activated) return false;
		owner.visible = true;
		owner.setRunning(true);
		const int x = control->rect.x + control->rect.w / 2;
		const int y = control->rect.y + control->rect.h / 2;
		if (!touch)
		{
			engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, x, y, false));
		}
		engine->pushEvent(AEvent(touch ? ET_FINGERDOWN : ET_MOUSEDOWN,
			touch ? 86 : mouseButton, x, y, false));
		owner.allHandleEvents();
		owner.onEvent();
		engine->pushEvent(AEvent(touch ? ET_FINGERUP : ET_MOUSEUP,
			touch ? 86 : mouseButton, x, y, false));
		owner.allHandleEvents();
		owner.onEvent();
		return engine->getEventCount() == 0;
	}
	static void selectSaveSlot(SaveLoad& menu, int index) { menu.selectSlot(index); }
	static bool dragStorageControl(Element& owner, const PElement& source, const PElement& target)
	{
		if (!source || !target) return false;
		auto* engine=Engine::getInstance(); owner.visible=true; owner.setRunning(true);
		const int x=source->rect.x+source->rect.w/2, y=source->rect.y+source->rect.h/2;
		const int tx=target->rect.x+target->rect.w/2, ty=target->rect.y+target->rect.h/2;
		for (auto event:std::vector<AEvent>{AEvent(ET_MOUSEMOTION,TOUCH_MOUSEID,x,y,false),AEvent(ET_MOUSEDOWN,MBC_MOUSE_LEFT,x,y,false),
			AEvent(ET_MOUSEMOTION,TOUCH_MOUSEID,tx,ty,false),AEvent(ET_MOUSEUP,MBC_MOUSE_LEFT,tx,ty,false)})
		{
			engine->pushEvent(event); owner.allHandleEvents(); owner.onEvent();
		}
		return engine->getEventCount()==0 && owner.currentDragItem==nullptr;
	}
	static bool storageRunning(const Element& owner) { return owner.logicRunning; }

	class CapturedResourceScene : public ResourceSelectScene
	{
	public:
		_shared_surface beforePrompt;
		_shared_surface afterPrompt;
	private:
		void onDrawEnd() override
		{
			beforePrompt = make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(), nullptr));
			ResourceSelectScene::onDrawEnd();
			afterPrompt = make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(), nullptr));
		}
	};

	static SDL_Renderer* exchangeRenderer(SDL_Renderer* renderer)
	{
		return Engine::renderer.exchange(renderer);
	}

	static void setLogicalSize(int width, int height)
	{
		Engine::getInstance()->EngineBase::width = width;
		Engine::getInstance()->EngineBase::height = height;
	}

	static std::array<int, 4> targetLifeBarSettings(const NpcInfoPanel& panel)
	{
		return {panel.lifeBarWidth, panel.lifeBarHeight,
			panel.lifeBarLeftAdjust, panel.lifeBarTopAdjust};
	}

	static void drawNpcInfo(NpcInfoPanel& panel) { panel.onDraw(); }
	static bool npcInfoPointerPassThrough(const std::shared_ptr<NpcInfoPanel>& panel, const Rect& bar)
	{
		class PointerProbe : public Element
		{
		public:
			int clicks = 0;
			void onClick() override { ++clicks; }
		};
		auto probe = std::make_shared<PointerProbe>(); probe->rect = bar;
		Element* parent = panel->parent;
		Element root; root.coverMouse = false; root.setRunning(true);
		root.addChild(probe); root.addChild(panel);
		const bool flags = !panel->coverMouse && !panel->needEvents && !isUIFocusElementAvailable(panel);
		for (const bool touch : {false, true}) clickControl(root, probe, touch);
		const bool result = flags && probe->clicks == 2 && !panel->hasPointerDownInTree(TOUCH_MOUSEID)
			&& Engine::getInstance()->getEventCount() == 0;
		root.removeChild(panel); if (parent) parent->addChild(panel);
		return result;
	}

	static bool dispatchOptionReturnClick(Option& option, bool useTouch)
	{
		Engine* engine = Engine::getInstance();
		const auto& control = option.rtnBtn;
		if (engine == nullptr || engine->getEventCount() != 0
			|| control == nullptr || !control->visible || !control->activated
			|| control->rect.w <= 0 || control->rect.h <= 0)
		{
			return false;
		}
		option.setRunning(true);
		option.result = erNone;
		const int pointerX = control->rect.x + control->rect.w / 2;
		const int pointerY = control->rect.y + control->rect.h / 2;
		const EventTouchID pointerId = useTouch ? 83 : TOUCH_MOUSEID;
		if (!useTouch)
		{
			engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, pointerX, pointerY, false));
		}
		engine->pushEvent(AEvent(useTouch ? ET_FINGERDOWN : ET_MOUSEDOWN,
			useTouch ? pointerId : MBC_MOUSE_LEFT, pointerX, pointerY, false));
		option.allHandleEvents();
		const bool pressed = engine->getEventCount() == 0
			&& control->touchingDownID == pointerId && option.logicRunning
			&& option.result == erNone;
		engine->pushEvent(AEvent(useTouch ? ET_FINGERUP : ET_MOUSEUP,
			useTouch ? pointerId : MBC_MOUSE_LEFT, pointerX, pointerY, false));
		option.allHandleEvents();
		return pressed && engine->getEventCount() == 0
			&& !option.logicRunning && option.result == erOK;
	}

	static bool dispatchOptionEscape(Option& option)
	{
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		option.setRunning(true);
		option.result = erNone;
		engine->pushEvent(AEvent(ET_KEYDOWN, KEY_ESCAPE, 0, 0, false));
		option.allHandleEvents();
		return engine->getEventCount() == 0
			&& !option.logicRunning && option.result == erOK;
	}

	static bool resourceProgressReplacesPreviousText()
	{
		using State = ResourceSelectScene::ResourceInstallDialogState;
		ResourceSelectScene scene;
		scene.rect = { 0, 0, 800, 480 };
		scene.resourceInstallDialogState = State::Downloading;
		auto worker = std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
		scene.resourceInstallWorkerResult = worker;
		worker->packageCount = 1;
		worker->totalBytes = 128 * 1024 * 1024;
		scene.drawResourceInstallOverlay();
		const auto first = scene.installProgressCache.value.image;
		const auto staticCount = scene.textCache.size();
		scene.drawResourceInstallOverlay();
		if (!first || scene.installProgressCache.value.image != first) return false;
		for (int i = 1; i <= 16; ++i)
		{
			worker->completedBytes = i * 1024 * 1024;
			scene.drawResourceInstallOverlay();
		}
		const auto latest = scene.installProgressCache.value.image;
		if (!latest || latest == first || scene.textCache.size() != staticCount) return false;
		scene.resourceInstallDialogState = State::Hidden;
		scene.refreshResourceInstallDialogControls();
		return !scene.installProgressCache.value.image && scene.textCache.size() == staticCount;
	}

	static void drawResourceSelection(ResourceSelectScene& scene)
	{
		scene.drawSelf();
	}

	static std::shared_ptr<FlatTextButton> entryUpdateBackButton(const ResourceSelectScene& scene)
	{
		for (const auto& child : scene.children)
		{
			if (child && child->name == "resource-select-install-back")
			{
				return std::dynamic_pointer_cast<FlatTextButton>(child);
			}
		}
		return nullptr;
	}

	static Rect resourcePanelRect(const ResourceSelectScene& scene)
	{
		return { scene.panelX, scene.panelY, scene.panelWidth, scene.panelHeight };
	}

	static bool saveTransferControls(ResourceSelectScene& scene)
	{
		using State = ResourceSelectScene::ResourceInstallDialogState;
		using Operation = ResourceSelectScene::ResourceInstallOperation;
		scene.resourceInstallDialogState = State::Hidden;
		scene.beginSaveManagement();
		const auto saved = std::find_if(scene.saveNamespaceEntries.begin(), scene.saveNamespaceEntries.end(),
			[](const auto& entry) { return entry.saveNamespace == "jxqy2"; });
		if (saved == scene.saveNamespaceEntries.end() || saved->saveSlotCount != 2) return false;
		scene.selectedSaveNamespaceIndex = static_cast<int>(saved - scene.saveNamespaceEntries.begin());
		scene.chooseSaveExport();
		bool ok = scene.resourceInstallDialogState == State::ChoosingSaveExport &&
			scene.saveTransferGame.id == "JXQY2" && scene.saveTransferGame.saveNamespace == "JXQY2" &&
			scene.saveTransferRoot().filename() == "jxqy2" &&
			scene.saveExportSlots == std::vector<int>{ SavePackage::AllSlots, 1, SavePackage::AutomaticSlot };
		scene.resourceInstallOperation = Operation::SaveManagement;
		scene.resourceInstallDialogState = State::BrowsingSaves;
		scene.saveNamespaceEntries = { { "test_mod", u8"测试模组", 1024, 2 } };
		scene.selectedSaveNamespaceIndex = 0;
		scene.setMainControlsAvailable(false);
		scene.refreshResourceInstallDialogControls();
		ok = ok && scene.saveExportButton->activated && scene.saveImportButton->activated;
		scene.saveTransferGame = { "TEST_MOD", u8"测试模组", "TEST_MOD", "1.0.0" };
		scene.saveTransferAction = ResourceSelectScene::SaveTransferAction::Export;
		ok = ok && scene.saveTransferRoot().filename() == "test_mod";
		scene.saveNamespaceEntries.push_back({ "other_mod", u8"另一模组", 1024, 1 });
		scene.selectedSaveNamespaceIndex = 1;
		ok = ok && scene.saveTransferRoot().filename() == "other_mod" &&
			scene.saveTransferGame.saveNamespace == "TEST_MOD";
		scene.saveTransferAction = ResourceSelectScene::SaveTransferAction::Import;
		ok = ok && scene.saveTransferRoot().filename() == "test_mod";
		scene.saveTransferAction = ResourceSelectScene::SaveTransferAction::Inspect;
		ok = ok && scene.saveTransferRoot().filename() == "test_mod";
		scene.saveNamespaceEntries.pop_back();
		scene.selectedSaveNamespaceIndex = 0;
		const auto inside = [](const Rect& inner, const Rect& outer)
		{
			return inner.x >= outer.x && inner.y >= outer.y &&
				inner.x + inner.w <= outer.x + outer.w && inner.y + inner.h <= outer.y + outer.h;
		};
		const Rect dialog = scene.getResourceInstallDialogRect();
		const Rect exportArea = scene.saveExportButton->rect;
		const Rect deleteArea = scene.resourceInstallPrimaryButton->rect;
		ok = ok && inside(exportArea, dialog) && inside(scene.saveImportButton->rect, dialog) &&
			!scene.resourceInstallPreviousPageButton->visible && !scene.resourceInstallNextPageButton->visible &&
			exportArea.y >= dialog.y + 130 && exportArea.y + exportArea.h + 8 == deleteArea.y &&
			exportArea.x == deleteArea.x && exportArea.w == deleteArea.w && exportArea.h == deleteArea.h;
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-secondary");
		scene.onHandleUIAction(UIAction::NavigateUp);
		ok = ok && scene.focusManager.getFocusedElement() == scene.saveImportButton;
		scene.onHandleUIAction(UIAction::NavigateLeft);
		ok = ok && scene.focusManager.getFocusedElement() == scene.saveExportButton;
		scene.onHandleUIAction(UIAction::Confirm);
		ok = ok && scene.saveTransferAction == ResourceSelectScene::SaveTransferAction::Export &&
			scene.resourceInstallDialogState == State::ChoosingSaveExport &&
			scene.saveTransferGame.id.empty() && scene.saveTransferGame.saveNamespace == "test_mod" &&
			scene.saveExportSlots.size() == SavePackage::AutomaticSlot + 1;
		scene.onHandleUIAction(UIAction::Cancel);
		ok = ok && scene.resourceInstallDialogState == State::BrowsingSaves &&
			scene.focusManager.getFocusedElement() == scene.saveExportButton;
		scene.resourceInstallOperation = Operation::SaveTransfer;
		scene.resourceInstallDialogState = State::ChoosingSaveExport;
		scene.saveExportSlots = { 0, 1, SavePackage::AutomaticSlot };
		scene.selectedTransferSlot = 0;
		scene.refreshResourceInstallDialogControls();
		scene.onHandleUIAction(UIAction::PagePrevious);
		ok = ok && scene.selectedTransferSlot == 2 && !scene.saveImportButton->visible;
		scene.onHandleUIAction(UIAction::PageNext);
		ok = ok && scene.selectedTransferSlot == 0;
		scene.onHandleUIAction(UIAction::Cancel);
		ok = ok && scene.resourceInstallDialogState == State::BrowsingSaves;
		scene.saveNamespaceEntries.clear();
		scene.refreshResourceInstallDialogControls();
		ok = ok && scene.saveImportButton->activated && !scene.saveExportButton->activated &&
			!scene.resourceInstallPrimaryButton->activated;
		scene.saveNamespaceEntries = { { "test_mod", u8"测试模组", 1024, 0 } };
		scene.selectedSaveNamespaceIndex = 0;
		scene.refreshResourceInstallDialogControls();
		ok = ok && scene.saveImportButton->activated && !scene.saveExportButton->activated;
		scene.saveNamespaceEntries = { { "test_mod", u8"测试模组", 1024, 2 } };
		scene.refreshResourceInstallDialogControls();
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-secondary");
		return ok;
	}

	static bool saveTransferPromptDoesNotCoverControls(const ResourceSelectScene& scene)
	{
		const auto prompt = scene.controllerPromptOptions();
		return scene.resourceInstallPrimaryButton->rect.y + scene.resourceInstallPrimaryButton->rect.h <= prompt.y &&
			scene.saveExportButton->rect.y + scene.saveExportButton->rect.h <= prompt.y;
	}

	static bool previewSaveImport(ResourceSelectScene& scene, const SavePackage::Package& package)
	{
		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::SaveTransfer;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::ConfirmingSaveImport;
		scene.pendingSavePackage = std::make_shared<SavePackage::Package>(package);
		scene.saveTransferGame = package.game();
		scene.selectedTransferSlot = package.slots().size() == 1 ? 1 : SavePackage::AllSlots;
		scene.saveImportWillOverwrite = true;
		scene.refreshResourceInstallDialogControls();
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-primary");
		scene.updateFocusPresentation();
		return scene.resourceInstallPrimaryButton->activated &&
			scene.resourceInstallPreviousPageButton->visible == (package.slots().size() == 1) &&
			scene.getResourceInstallDialogRect().y + 170 < scene.getResourceInstallPreviousPageButtonRect().y;
	}

	static bool importedSaveIsReadableInGame(ResourceSelectScene& scene, const SavePackage::Package& package)
	{
		const auto previousNamespace = File::getActiveSaveNamespace();
		scene.saveTransferGame = package.game();
		scene.saveTransferGame.saveNamespace = "TEST_MOD";
		scene.saveTransferAction = ResourceSelectScene::SaveTransferAction::Import;
		File::setActiveSaveNamespace("TEST_MOD");
		const auto root = scene.saveTransferRoot();
		std::string error;
		const bool imported = SavePackage::importTo(package, scene.saveTransferGame, root, 2, error);
		std::unique_ptr<char[]> player;
		int length = 0;
		const bool hasSave = SaveFileManager::HasSaveFile(2);
		const bool readPlayer = File::readFile("save/rpg2/player0.ini", player, length);
		bool ok = imported && root.filename() == "test_mod" && hasSave && readPlayer &&
			std::string(player.get(), length) == "[Player]\nLife=98765\n";
		{
			SaveLoad menu(false, true);
			menu.selectSlot(1);
			const bool screenshot = menu.snap && menu.snap->impImage;
			ok = ok && screenshot;
			menu.requestLoad();
			const bool requested = menu.getResult(erLoad);
			ok = ok && requested;
			if (!ok) std::cerr << "Import runtime detail: imported=" << imported << " hasSave=" << hasSave
				<< " readPlayer=" << readPlayer << " screenshot=" << screenshot << " requested=" << requested
				<< " index=" << menu.index << " rows=" << (menu.listBox ? menu.listBox->itemButton.size() : 0)
				<< " root=" << File::getActiveResourceRoot() << '\n';
		}
		if (!ok) std::cerr << "Imported save runtime routing failed: " << root.u8string() << ' ' << error << '\n';
		File::setActiveSaveNamespace(previousNamespace);
		return ok;
	}

	static bool auditResourceSurfaces(CapturedResourceScene& scene)
	{
		bool ok = true;
		const auto centeredInDialog = [&](const Rect& button)
		{
			const Rect dialog = scene.getResourceInstallDialogRect();
			return button.x == dialog.x + (dialog.w - button.w) / 2;
		};
		const auto alignedAbove = [](const Rect& upper, const Rect& lower)
		{
			return upper.x == lower.x && upper.w == lower.w && upper.h == lower.h && upper.y + upper.h < lower.y;
		};
		const auto verify = [&](bool condition, const std::string& message)
		{
			if (!condition) std::cerr << "Resource audit " << scene.rect.w << 'x' << scene.rect.h << ": " << message << '\n';
			ok = condition && ok;
		};
		const auto capture = [&](const std::string& label, const std::vector<Rect>& controls)
		{
			scene.drawSelf();
			for (const Rect& area : controls)
			{
				bool intact = area.x >= 0 && area.y >= 0 && area.x + area.w <= scene.rect.w && area.y + area.h <= scene.rect.h;
				for (int y = area.y; intact && y < area.y + area.h; ++y)
				{
					for (int x = area.x; intact && x < area.x + area.w; ++x)
					{
						Uint8 r, g, b, a, cr, cg, cb, ca;
						intact = SDL_ReadSurfacePixel(scene.beforePrompt.get(), x, y, &r, &g, &b, &a) &&
							SDL_ReadSurfacePixel(scene.afterPrompt.get(), x, y, &cr, &cg, &cb, &ca) &&
							r == cr && g == cg && b == cb && a == ca;
					}
				}
				verify(intact, label + " controls stay visible in the final composition");
			}
			if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				const auto path = std::filesystem::u8path(directory) / ("audit-" + label + "-" +
					std::to_string(scene.rect.w) + "x" + std::to_string(scene.rect.h) + ".png");
				verify(IMG_SavePNG(scene.afterPrompt.get(), path.string().c_str()), "write " + label);
			}
		};
		scene.loadSceneImages();
		scene.resourceList->setFrameImages(scene.itemFrameImage, scene.selectedItemFrameImage);
		scene.semanticFocusVisible = scene.focusManager.focusNode("resource-list");
		scene.keyboardSemanticFocus = false;
		scene.drawSelf();
		std::vector<Rect> cards;
		for (const auto& card : scene.resourceList->cards)
		{
			if (!card->visible) continue;
			cards.push_back(card->rect);
			verify(card->rect.y + card->rect.h <= scene.resourceListArea.y + scene.resourceListArea.h,
				"whole card fits the list viewport");
		}
		capture("main", cards);
		const int previousSelection = scene.resourceList->getSelectedIndex();
		const int revisionIndex = resourceEntryIndexByGameId(scene, "YYCS_PLAYER_REVISION");
		const int sampleIndex = revisionIndex >= 0 ? revisionIndex : previousSelection;
		if (sampleIndex >= 0)
		{
			// Supply a catalog match locally so all button states are reproducible offline.
			const auto previousCatalogState = scene.catalogCheckState;
			auto& entry = scene.resourceEntries[sampleIndex];
			const auto previousEntry = entry;
			entry.onlineAvailable = true;
			entry.onlineVersion = entry.localVersion;
			scene.catalogCheckState = ResourceSelectScene::CatalogCheckState::Ready;
			selectResourceEntry(scene, sampleIndex);
			for (bool hasDownload : {false, true})
			{
				for (bool hasRemove : {false, true})
				{
					scene.onlineActionButton->visible = hasDownload;
					scene.resourceRemoveButton->visible = hasRemove;
					scene.updateLayout(scene.rect.w, scene.rect.h);
					const Rect title = scene.detailTitleArea;
					const Rect download = scene.onlineActionButton->rect;
					const Rect remove = scene.resourceRemoveButton->rect;
					verify(title.h > 0 && title.w == scene.detailBodyArea.w &&
						title.y + title.h <= scene.coverArea.y &&
						(!hasDownload || title.y + title.h <= download.y) &&
						(!hasRemove || title.y + title.h <= remove.y) &&
						(!hasDownload || !hasRemove || remove.x + remove.w <= download.x),
						"the full-width title clears the cover and each visible action");
				}
			}
			capture("detail-title-actions", {scene.detailTitleArea, scene.resourceRemoveButton->rect,
				scene.onlineActionButton->rect});
			const auto& card = scene.resourceList->cards[sampleIndex];
			if (card->descriptionButton->visible)
			{
				const Rect title = card->titleLabel->rect;
				const Rect button = card->descriptionButton->rect;
				verify(title.y + title.h <= button.y || title.x + title.w <= button.x,
					"the card title clears its description button");
				if (revisionIndex >= 0 && scene.rect.w == 1000 && scene.rect.h == 500)
				{
					int width = 0, height = 0;
					verify(scene.engine->measureText(card->content.title, card->titleLabel->minimumFontSize,
						width, height) && (width <= title.w || (card->titleLabel->autoNextLine
							&& card->titleLabel->getRenderedTextHeight() <= title.h)),
						"the complete revision name fits on the card in the rendered font");
				}
			}
			scene.selectedDetails.name.clear();
			for (int repeat = 0; repeat < 10; ++repeat)
			{
				scene.selectedDetails.name += u8"月影传说（玩家修订版）";
			}
			scene.selectedDetails.titleWidth = 0;
			scene.updateLayout(scene.rect.w, scene.rect.h);
			std::string renderedName;
			for (const auto& line : scene.selectedDetails.titleLines)
			{
				int width = 0, height = 0;
				verify(scene.engine->measureText(line, scene.selectedDetails.titleFontSize, width, height)
					&& width <= scene.detailTitleArea.w, "each title line fits at its actual font size");
				renderedName += line;
			}
			verify(renderedName == scene.selectedDetails.name && scene.selectedDetails.titleLines.size() > 2,
				"the wrapped title retains every character, including the last page");
			entry = previousEntry;
			scene.catalogCheckState = previousCatalogState;
			selectResourceEntry(scene, previousSelection);
		}
		const bool programUpdateAvailable = presentProgramUpdateAction(scene);
		scene.drawSelf();
		const std::vector<std::shared_ptr<FlatTextButton>> header = { scene.cheatHelpButton,
			scene.saveManagementButton, scene.displaySettingsButton, scene.programActionButton,
			scene.checkUpdatesButton, scene.exitButton };
		for (std::size_t index = 0; index < header.size(); ++index)
		{
			if (!header[index] || !header[index]->visible) continue;
			for (std::size_t other = index + 1; other < header.size(); ++other)
			{
				if (!header[other] || !header[other]->visible) continue;
				const Rect a = header[index]->rect, b = header[other]->rect;
				verify(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y,
					"header actions do not overlap with program update available");
			}
		}
		capture("program-action", {});
		if (scene.compactMobileLayout)
		{
			scene.focusManager.focusNode("check-updates");
			scene.onHandleUIAction(UIAction::NavigateLeft);
			const PElement settings = scene.displaySettingsButton
				? scene.displaySettingsButton : scene.saveManagementButton;
			verify(scene.focusManager.getFocusedElement() == (programUpdateAvailable
				? scene.programActionButton : settings),
				"header left follows the visible action order");
			scene.onHandleUIAction(UIAction::NavigateLeft);
			verify(scene.focusManager.getFocusedElement() == (programUpdateAvailable
				? settings : scene.displaySettingsButton
					? scene.saveManagementButton : scene.cheatHelpButton),
				"the next header action follows the visible action order");
			scene.focusManager.focusNode("check-updates");
			scene.onHandleUIAction(UIAction::NavigateDown);
			verify(scene.focusManager.getFocusedElement() == scene.resourceList,
				"compact header down enters the resource list");
		}
		activateProgramUpdate(scene);
		scene.drawSelf();
		capture("program-confirm", { scene.resourceInstallPrimaryButton->rect, scene.resourceInstallSecondaryButton->rect });
		scene.dismissResourceInstallDialog();
		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::OnlineDownload;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Confirming;
		scene.resourceUpdatePromptedByEntry = true;
		scene.pendingResourceInstall.requestedResourceInstalled = true;
		scene.pendingResourceInstall.requestedGameId = "ENTRY_UPDATE";
		scene.setMainControlsAvailable(false);
		const auto entryBack = entryUpdateBackButton(scene);
		for (const int itemCount : { 1, 5 })
		{
			scene.pendingResourceInstall.items.clear();
			for (int index = 0; index < itemCount; ++index)
			{
				ResourceSelectScene::ResourceInstallConfirmationItem item;
				item.title = u8"待更新游戏 " + std::to_string(index + 1);
				item.version = "1.0.1";
				item.targetDirectoryName = "entry-update-" + std::to_string(index + 1);
				item.releaseNotes = u8"更新游戏资源，返回后可以重新选择其他游戏。";
				item.replacing = true;
				scene.pendingResourceInstall.items.push_back(item);
			}
			scene.refreshResourceInstallDialogControls();
			scene.semanticFocusVisible = scene.focusManager.focusNode("install-secondary");
			verify(entryBack && entryBack->visible && entryBack->activated,
				"entry update has an explicit touch Back action");
			if (entryBack)
			{
				std::vector<Rect> controls = { scene.resourceInstallPrimaryButton->rect,
					scene.resourceInstallSecondaryButton->rect, entryBack->rect };
				if (itemCount > 1)
				{
					controls.push_back(scene.resourceInstallPreviousPageButton->rect);
					controls.push_back(scene.resourceInstallNextPageButton->rect);
				}
				capture(itemCount == 1 ? "entry-update" : "entry-update-pages", controls);
			}
		}
		scene.pendingDownloadUsesMeteredNetwork = true;
		scene.pendingMeteredDownloadConfirmed = true;
		scene.refreshResourceInstallDialogControls();
		verify(!entryBack || (!entryBack->visible && !entryBack->activated),
			"metered confirmation keeps its existing Back action without a duplicate");
		scene.dismissResourceInstallDialog();
		verify(!entryBack || (!entryBack->visible && !entryBack->activated),
			"entry Back is unavailable after the prompt closes");
		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::ResourceRemoval;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Confirming;
		scene.pendingResourceRemoval.entries.clear();
		for (int index = 0; index < 4; ++index)
		{
			ResourceManager::ResourceRemovalEntry entry;
			entry.name = u8"待删除游戏 " + std::to_string(index + 1);
			entry.version = "1.0.0";
			scene.pendingResourceRemoval.entries.push_back(entry);
		}
		scene.setMainControlsAvailable(false);
		scene.refreshResourceInstallDialogControls();
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-secondary");
		scene.drawSelf();
		verify(alignedAbove(scene.resourceInstallPreviousPageButton->rect, scene.resourceInstallPrimaryButton->rect) &&
			alignedAbove(scene.resourceInstallNextPageButton->rect, scene.resourceInstallSecondaryButton->rect) &&
			!scene.resourceInstallPrimaryButton->activated &&
			scene.resourceInstallPrimaryButton->getStyle().normal.textColor != scene.resourceInstallSecondaryButton->getStyle().normal.textColor,
			"save policy choices align with the actions and deletion stays visibly disabled until a choice");
		capture("resource-removal", { scene.resourceInstallPrimaryButton->rect,
			scene.resourceInstallSecondaryButton->rect, scene.resourceInstallPreviousPageButton->rect,
			scene.resourceInstallNextPageButton->rect });
		scene.dismissResourceInstallDialog();
		scene.showCheatHelp(true);
		scene.drawSelf();
		capture("cheat", { scene.cheatHelpCloseButton->rect });
		scene.onHandleUIAction(UIAction::Cancel);
		verify(!scene.cheatHelpVisible && scene.focusManager.getFocusedElement() == scene.cheatHelpButton,
			"cheat back restores its entry");
#if !defined(__MOBILE__)
		scene.desktopDisplays = { DesktopDisplayInfo{} };
		scene.pendingDisplaySettings = {};
		scene.displaySettingsVisible = true;
		scene.setMainControlsAvailable(false);
		scene.refreshDisplaySettingsOptions();
		scene.setDisplaySettingsControlsVisible(true);
		scene.semanticFocusVisible = scene.focusManager.focusNode("display-settings-next-1");
		scene.drawSelf();
		std::vector<Rect> settings{ scene.displaySettingsApplyButton->rect,
			scene.displaySettingsClearCacheButton->rect, scene.displaySettingsBackButton->rect };
		for (const auto& button : scene.displaySettingsNextButtons) settings.push_back(button->rect);
		capture("settings", settings);
		verify(settings.back().y + settings.back().h + 24 <= settings.front().y,
			"last display setting leaves space for status and apply buttons");
		scene.onHandleUIAction(UIAction::Cancel);
#endif
		for (int failure = 0; failure < 8; ++failure)
		{
			scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::OnlineDownload;
			scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Downloading;
			scene.resourceInstallWorkerResult = std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
			auto& preparation = scene.resourceInstallWorkerResult->preparation;
			preparation.failedGameId = "JIAN_ER_GAI_CHENGHE_1_041";
			preparation.status = OnlineUpdate::ResourceDownloadPreparationStatus::DownloadFailed;
			preparation.downloadResult.status = failure == 0 ? OnlineUpdate::HttpsDownloadStatus::NetworkError
				: failure == 1 ? OnlineUpdate::HttpsDownloadStatus::HttpError
				: failure == 2 ? OnlineUpdate::HttpsDownloadStatus::InsufficientDiskSpace
				: OnlineUpdate::HttpsDownloadStatus::WriteFailed;
			preparation.downloadResult.httpStatus = 404;
			if (failure == 4)
			{
				preparation.status = OnlineUpdate::ResourceDownloadPreparationStatus::PackageValidationFailed;
				preparation.packageResult.status = OnlineUpdate::ResourcePackageArchiveStatus::InsufficientDiskSpace;
				preparation.packageResult.uncompressedBytes = 3ULL * 1024 * 1024 * 1024;
				preparation.packageResult.availableDiskBytes = 1024ULL * 1024 * 1024;
			}
			if (failure >= 5)
			{
				preparation.status = OnlineUpdate::ResourceDownloadPreparationStatus::PackageValidationFailed;
				preparation.packageResult.status = OnlineUpdate::ResourcePackageArchiveStatus::ExtractionFailed;
				preparation.packageResult.stage = OnlineUpdate::ResourcePackageArchiveStage::ApplyingOverlay;
				preparation.workspacePath = std::filesystem::u8path("test-workspace");
				preparation.packageResult.filesystemPath = preparation.workspacePath / "prepared/package-0/game_profile.ini";
				preparation.packageResult.filesystemError = std::make_error_code(std::errc::permission_denied);
				if (failure == 6)
				{
					preparation.packageResult.stage = OnlineUpdate::ResourcePackageArchiveStage::ManifestValidation;
					preparation.packageResult.status = OnlineUpdate::ResourcePackageArchiveStatus::MinimumEngineVersionMismatch;
					preparation.packageResult.filesystemError.clear();
				}
				if (failure == 7)
				{
					preparation.status = OnlineUpdate::ResourceDownloadPreparationStatus::CleanupFailed;
					preparation.packageResult.cleanupFailed = true;
				}
			}
			GameLoading::ExclusiveLoadingCompletion completion;
			completion.taskResult = GameLoading::LoadingTaskResult::success();
			scene.setMainControlsAvailable(false);
			scene.finishResourceInstall(completion);
			const auto& message = scene.resourceInstallDialogMessage;
			const std::array<const char*, 8> reasons = { u8"网络", "404", u8"空间不足", u8"无法写入", u8"无法解压",
				u8"拒绝访问", u8"最低引擎版本", u8"暂存清理未完成" };
			verify(message.find(reasons[failure]) != std::string::npos && message.find(preparation.failedGameId) != std::string::npos,
				"download failure identifies its cause and resource");
			if (failure >= 5)
			{
				verify(message.find("game_profile.ini") != std::string::npos && message.find(u8"阶段：") != std::string::npos,
					"package failure identifies the stage and file");
				verify(failure == 6 || message.find("generic:") != std::string::npos,
					"write errors expose their system error category and value");
			}
			const Rect dialog = scene.getResourceInstallDialogRect();
			const auto lines = TextLayout::wrapUtf8Text(message,
				TextLayout::charactersPerLineForWidth(dialog.w - 64, 17));
			verify(static_cast<int>(lines.size()) * 19 <= scene.getResourceInstallPrimaryButtonRect().y - dialog.y - 104,
				"download failure and recovery steps fit without truncation: " + std::to_string(failure));
			verify(centeredInDialog(scene.resourceInstallPrimaryButton->rect), "single Close action is centered");
			capture("download-failure-" + std::to_string(failure), { scene.resourceInstallPrimaryButton->rect });
			scene.dismissResourceInstallDialog();
		}
		using Operation = ResourceSelectScene::ResourceInstallOperation;
		using State = ResourceSelectScene::ResourceInstallDialogState;
		for (auto operation : { Operation::OnlineDownload, Operation::ProgramDownload })
		{
			scene.resourceInstallOperation = operation;
			scene.setMainControlsAvailable(false);
			scene.resourceInstallWorkerResult = std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
			scene.resourceInstallWorkerResult->packageCount = 1;
			for (auto state : { State::Downloading, State::Cancelling })
			{
				scene.resourceInstallDialogState = state;
				scene.refreshResourceInstallDialogControls();
				const auto& cancel = scene.resourceInstallSecondaryButton;
				verify(!scene.resourceInstallPrimaryButton->visible && cancel->visible && centeredInDialog(cancel->rect) &&
					cancel->activated == (state == State::Downloading), "single download action stays centered during cancellation");
				const std::string label = operation == Operation::OnlineDownload ? "game" : "program";
				capture(label + (state == State::Downloading ? "-download" : "-cancelling"), { cancel->rect });
			}
			scene.dismissResourceInstallDialog();
		}
#if defined(__ANDROID__) || defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
		const auto cancellationRoot = makeUniqueTestDirectory("jxqy-download-retention");
		const auto partialDirectory = cancellationRoot / ".jxqy-update/downloads";
		std::filesystem::create_directories(partialDirectory);
		const auto partial = partialDirectory / "4096-11111111.part";
		const auto commonPartial = partialDirectory / "8192-22222222.part";
		const auto unrelated = partialDirectory / "4096-33333333.part";
		const auto installed = cancellationRoot / "installed-resource";
		const auto save = cancellationRoot / "player-save";
		for (const auto& path : { partial, unrelated, installed, save })
		{
			std::ofstream output(path, std::ios::binary);
			output << std::string(1024, 'p');
		}
		{
			std::ofstream output(commonPartial, std::ios::binary);
			output << std::string(2048, 'c');
		}
		const std::map<std::filesystem::path, std::uint64_t> partialFiles = { { partial, 4096 }, { commonPartial, 8192 } };
		const auto touchDownloadControl = [&](const std::shared_ptr<FlatTextButton>& control)
		{
			// This audit also draws controller prompts. Settle the touch layout
			// before choosing coordinates for a synthetic touch gesture.
			scene.hideSemanticFocus();
			scene.updateLayout(scene.rect.w, scene.rect.h);
			return dispatchResourceControlClickAcrossLayout(scene, control, true);
		};
		// Enter the Android import states without invoking the system file picker.
		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::ResourceImport;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::ChoosingImportType;
		scene.setMainControlsAvailable(false);
		scene.refreshResourceInstallDialogControls();
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-primary");
		scene.drawSelf();
		const Rect full = scene.resourceInstallPrimaryButton->rect;
		const Rect patch = scene.resourceInstallSecondaryButton->rect;
		const Rect back = scene.resourceInstallPreviousPageButton->rect;
		verify(centeredInDialog(back) && back.w == full.w && back.h == full.h &&
			back.w == patch.w && back.h == patch.h && back.y + back.h < full.y &&
			full.y == patch.y && full.x + full.w < patch.x,
			"import Back matches both actions and is centered above them");
		capture("import-kind", { back, full, patch });
		verify(touchDownloadControl(scene.resourceInstallPreviousPageButton) &&
			scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden,
			"touching import Back returns to the resource list");

		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::ResourceImport;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Downloading;
		scene.resourceInstallWorkerResult = std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
		scene.resourceInstallWorkerResult->progressStage =
			ResourceSelectScene::ResourceInstallProgressStage::ValidatingAndExtracting;
		scene.resourceInstallWorkerResult->packageCount = 1;
		scene.resourceInstallWorkerResult->totalBytes = 1ULL << 30;
		scene.setMainControlsAvailable(false);
		scene.refreshResourceInstallDialogControls();
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-secondary");
		scene.drawSelf();
		const Rect cancel = scene.resourceInstallSecondaryButton->rect;
		verify(!scene.resourceInstallPrimaryButton->visible && centeredInDialog(cancel) &&
			cancel.w == full.w && cancel.h == full.h, "cancel import is centered at action size");
		capture("import-progress", { cancel });
		scene.resourceInstallRunner = std::make_unique<GameLoading::ExclusiveLoadingRunner>(
			[](const GameLoading::LoadingCancellationToken&)
			{
				return GameLoading::LoadingTaskResult::cancellation();
			});
		verify(touchDownloadControl(scene.resourceInstallSecondaryButton) &&
			scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Cancelling &&
			!scene.resourceInstallSecondaryButton->activated && centeredInDialog(scene.resourceInstallSecondaryButton->rect),
			"cancel import stays centered and disables on touch");
		scene.resourceInstallRunner.reset();
		scene.dismissResourceInstallDialog();

		scene.pendingResourceInstall.partialDownloadFiles = partialFiles;
		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::OnlineDownload;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Downloading;
		scene.resourceInstallWorkerResult = std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
		std::atomic<bool> releaseWorker{ false };
		scene.resourceInstallRunner = std::make_unique<GameLoading::ExclusiveLoadingRunner>(
			[&releaseWorker, partial](const GameLoading::LoadingCancellationToken& token)
			{
				const auto deadline = SDL_GetTicks() + 5000;
				while ((!token.isCancellationRequested() || !releaseWorker.load()) && SDL_GetTicks() < deadline) SDL_Delay(1);
				std::ofstream output(partial, std::ios::binary | std::ios::app);
				output << std::string(512, 't');
				return GameLoading::LoadingTaskResult::cancellation();
			});
		scene.setMainControlsAvailable(false);
		scene.refreshResourceInstallDialogControls();
		verify(touchDownloadControl(scene.resourceInstallSecondaryButton),
			"touch requests download cancellation");
		verify(scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Cancelling &&
			scene.resourceInstallRunner->isCancellationRequested(), "wait for the worker before offering cleanup");
		scene.finishDownloadCancellation(true);
		verify(std::filesystem::exists(partial), "cleanup cannot delete an active download");
		releaseWorker.store(true);
		const auto cancellationDeadline = SDL_GetTicks() + 6000;
		while (scene.resourceInstallRunner && SDL_GetTicks() < cancellationDeadline)
		{
			scene.pollResourceInstall();
			SDL_Delay(1);
		}
		verify(!scene.resourceInstallRunner && scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::ChoosingDownloadRetention &&
			scene.resourceInstallDialogMessage.find("3.5 KiB") != std::string::npos,
			"manual cancellation reports final resource and common prefix sizes after the worker stops");
		scene.drawSelf();
		const Rect retentionDialog = scene.getResourceInstallDialogRect();
		verify(static_cast<int>(TextLayout::wrapUtf8Text(scene.resourceInstallDialogMessage,
			TextLayout::charactersPerLineForWidth(retentionDialog.w - 64, 17)).size()) * 19 <=
			scene.getResourceInstallPrimaryButtonRect().y - retentionDialog.y - 104, "retention explanation fits without truncation");
		capture("download-retention", { scene.resourceInstallPrimaryButton->rect, scene.resourceInstallSecondaryButton->rect });
		verify(touchDownloadControl(scene.resourceInstallPrimaryButton) &&
			scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			std::filesystem::file_size(partial) == 1536, "keep progress preserves the exact download prefix");
		scene.pendingResourceInstall.partialDownloadFiles = partialFiles;
		scene.setMainControlsAvailable(false);
		scene.showDownloadRetentionChoice();
		scene.onHandleUIAction(UIAction::Cancel);
		verify(scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			std::filesystem::exists(partial), "back defaults to keeping progress");
		scene.pendingResourceInstall.partialDownloadFiles = partialFiles;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Downloading;
		scene.resourceInstallWorkerResult = std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
		GameLoading::ExclusiveLoadingCompletion interrupted;
		interrupted.taskResult = GameLoading::LoadingTaskResult::cancellation();
		scene.finishResourceInstall(interrupted);
		verify(scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			std::filesystem::file_size(partial) == 1536 && std::filesystem::file_size(commonPartial) == 2048,
			"automatic interruption keeps all progress without a cleanup prompt");
		scene.pendingResourceInstall.partialDownloadFiles = partialFiles;
		scene.setMainControlsAvailable(false);
		scene.showDownloadRetentionChoice();
		verify(touchDownloadControl(scene.resourceInstallSecondaryButton) &&
			scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			!std::filesystem::exists(partial) && !std::filesystem::exists(commonPartial) &&
			scene.catalogStatusText.find("3.5 KiB") != std::string::npos,
			"clear removes only this download's resource/common prefixes and reports reclaimed space");
		verify(std::filesystem::file_size(unrelated) == 1024 && std::filesystem::file_size(installed) == 1024 &&
			std::filesystem::file_size(save) == 1024, "cleanup preserves other downloads, installed resources and saves");
		std::error_code fixtureError;
		std::filesystem::create_directory(partial, fixtureError);
		verify(!fixtureError, "create the unexpected-entry fixture after cleanup");
		scene.pendingResourceInstall.partialDownloadFiles = partialFiles;
		scene.setMainControlsAvailable(false);
		scene.showDownloadRetentionChoice();
		scene.activateResourceDialogSecondary();
		verify(scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::ChoosingDownloadRetention &&
			std::filesystem::is_directory(partial) && scene.resourceInstallDialogMessage.find(u8"未能清理") != std::string::npos,
			"unexpected entries are left alone and a cleanup failure is actionable");
		scene.onHandleUIAction(UIAction::Cancel);
		std::filesystem::remove_all(cancellationRoot);
		scene.showExternalResourceDialog(true);
		scene.drawSelf();
		capture("external", { scene.externalResourceConfirmButton->rect, scene.externalResourceCancelButton->rect });
		scene.hideExternalResourceDialog(true);
#endif
		scene.beginSaveManagement();
		verify(scene.focusManager.getFocusedElement() != scene.resourceInstallPrimaryButton,
			"save management does not start on delete");
		scene.saveNamespaceEntries = { { "first", u8"第一游戏", 1024, 2 }, { "second", u8"第二游戏", 2048, 3 } };
		scene.selectedSaveNamespaceIndex = 0;
		scene.refreshResourceInstallDialogControls();
		verify(alignedAbove(scene.resourceInstallPreviousPageButton->rect, scene.saveExportButton->rect) &&
			alignedAbove(scene.resourceInstallNextPageButton->rect, scene.saveImportButton->rect) &&
			alignedAbove(scene.saveExportButton->rect, scene.resourceInstallPrimaryButton->rect) &&
			alignedAbove(scene.saveImportButton->rect, scene.resourceInstallSecondaryButton->rect) &&
			scene.resourceInstallPreviousPageButton->rect.y >= scene.getResourceInstallDialogRect().y + 130,
			"save pages sit below the summary and above two aligned action rows");
		scene.semanticFocusVisible = scene.focusManager.focusNode("install-secondary");
		scene.onHandleUIAction(UIAction::NavigateUp);
		verify(scene.focusManager.getFocusedElement() == scene.saveImportButton, "up from Close focuses Import");
		scene.onHandleUIAction(UIAction::NavigateUp);
		verify(scene.focusManager.getFocusedElement() == scene.resourceInstallNextPageButton, "up from Import changes game");
		scene.onHandleUIAction(UIAction::Confirm);
		const auto focused = scene.focusManager.getFocusedElement();
		verify(scene.selectedSaveNamespaceIndex == 1 && focused && focused->visible && focused->activated,
			"last save page keeps an available focus");
		capture("save-pages", { scene.resourceInstallPrimaryButton->rect, scene.resourceInstallSecondaryButton->rect,
			scene.saveExportButton->rect, scene.saveImportButton->rect,
			scene.resourceInstallPreviousPageButton->rect, scene.resourceInstallNextPageButton->rect });
		scene.onHandleUIAction(UIAction::NavigateDown);
		verify(scene.focusManager.getFocusedElement() == scene.saveExportButton, "down from Previous focuses Export");
		scene.resourceInstallOperation = ResourceSelectScene::ResourceInstallOperation::SaveTransfer;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Completed;
		scene.refreshResourceInstallDialogControls();
		scene.activateResourceDialogPrimary();
		verify(scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::BrowsingSaves,
			"transfer completion returns to save management");
		scene.dismissResourceInstallDialog();
		verify(scene.focusManager.getFocusedElement() == scene.saveManagementButton,
			"save management back restores its entry");
		return ok;
	}

	static bool resourceDescriptionPaging(CapturedResourceScene& scene,
		HeadlessPhysicalInputTest::FrameDriver& driver, VirtualGamepadTest::VirtualGamepad& gamepad)
	{
		const auto previousDetails = scene.selectedDetails;
		const int selected = scene.resourceList->getSelectedIndex();
		const int firstVisible = scene.resourceList->getFirstVisibleIndex();
#ifdef __MOBILE__
		const auto& entry = scene.resourceList->cards.at(selected)->descriptionButton;
		if (entry == nullptr || !entry->visible || !entry->activated)
		{
			return false;
		}
#endif
		scene.selectedDetails.name = u8"资源简介翻页测试";
		scene.selectedDetails.description = u8"正文第一行。\n\n";
		scene.selectedDetails.descriptionWidth = 0;
		for (int line = 0; line < 10; ++line)
		{
			scene.selectedDetails.description +=
				u8"这段文字用于检查狭窄窗口中的自动换行，以及浏览简介时的资源列表位置。\n";
		}
		scene.selectedDetails.description += u8"这是正文最后一行。";

		const auto capture = [&](const char* label)
		{
			drawResourceSelection(scene);
			if (const char* output = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				const auto file = std::filesystem::u8path(output) /
					(std::string("resource-description-") + std::to_string(scene.rect.w) + "x" +
						std::to_string(scene.rect.h) + "-" + label + ".png");
				return scene.afterPrompt && IMG_SavePNG(scene.afterPrompt.get(), file.string().c_str());
			}
			return true;
		};
		const auto listUnchanged = [&]()
		{
			return scene.resourceList->getSelectedIndex() == selected &&
				scene.resourceList->getFirstVisibleIndex() == firstVisible;
		};
		Engine* engine = Engine::getInstance();
		const auto swipe = [&](const Rect& area, int deltaY, EventType endEvent = ET_FINGERUP)
		{
			const int x = area.x + area.w / 2;
			const int y = area.y + area.h / 2;
			const EventTouchID touchId = 58;
			engine->pushEvent(AEvent(ET_FINGERDOWN, touchId, x, y, false));
			engine->pushEvent(AEvent(ET_FINGERMOTION, touchId, x, y + deltaY, false));
			engine->pushEvent(AEvent(endEvent, touchId, x, y + deltaY, false));
			scene.allHandleEvents();
		};
		const auto dragDescriptionThumb = [&](bool toEnd)
		{
			const Rect track = scene.descriptionScrollbar->rect;
			const Rect thumb = scene.descriptionScrollbar->getThumbRect();
			const int targetY = toEnd ? track.y + track.h - 1 : track.y;
			swipe(thumb, targetY - (thumb.y + thumb.h / 2));
		};
		const auto verify = [&](bool passed, const char* message)
		{
			if (!passed)
			{
				std::cerr << "FAIL description " << scene.rect.w << 'x' << scene.rect.h
					<< ": " << message << std::endl;
			}
			return passed;
		};
		bool ok = capture("inline-first");
		const Rect inlineArea = scene.inlineDescriptionArea;
		const int inlinePageCount = scene.selectedDetails.descriptionPageCount;
		ok = inlineArea.w > 0 && inlineArea.h > 0 && inlinePageCount > 1 &&
			scene.selectedDetails.descriptionPage == 0 && scene.descriptionScrollbar->visible && ok;
		dragDescriptionThumb(true);
		ok = verify(scene.selectedDetails.descriptionPage == inlinePageCount - 1 && listUnchanged(),
			"dragging the inline thumb reaches the last description page") && ok;
		ok = capture("inline-scrollbar-end") && ok;
		dragDescriptionThumb(false);
		ok = scene.selectedDetails.descriptionPage == 0 && listUnchanged() && ok;
#ifndef __MOBILE__
		const Rect thumb = scene.descriptionScrollbar->getThumbRect();
		const int thumbX = thumb.x + thumb.w / 2;
		const int thumbY = thumb.y + thumb.h / 2;
		const int listX = scene.resourceListArea.x + scene.resourceListArea.w / 2;
		const int listY = scene.resourceList->cards.at(firstVisible)->rect.y + 15;
		engine->pushEvent(AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, thumbX, thumbY, false));
		engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, listX, listY, false));
		engine->pushEvent(AEvent(ET_MOUSEUP, MBC_MOUSE_LEFT, listX, listY, false));
		scene.allHandleEvents();
		ok = verify(listUnchanged(), "a description thumb held across the resource list keeps its input") && ok;
		ok = capture("inline-mouse-drag") && ok;
		dragDescriptionThumb(false);
		ok = scene.selectedDetails.descriptionPage == 0 && ok;
#endif
		swipe(inlineArea, -8);
		swipe(inlineArea, -48, ET_FINGERCANCEL);
		ok = scene.selectedDetails.descriptionPage == 0 && listUnchanged() && ok;
		swipe(inlineArea, -48);
		ok = scene.selectedDetails.descriptionPage == 1 && listUnchanged() && ok;
		ok = capture("inline-swiped") && ok;
		swipe(inlineArea, 48);
		ok = scene.selectedDetails.descriptionPage == 0 && listUnchanged() && ok;
#ifdef __MOBILE__
		for (int page = 0; page <= inlinePageCount; ++page)
		{
			swipe(inlineArea, -48);
		}
#else
		for (int page = 0; page <= inlinePageCount; ++page)
		{
			AEvent wheel(ET_MOUSEWHEEL, 1, inlineArea.x + inlineArea.w / 2,
				inlineArea.y + inlineArea.h / 2, false);
			ok = scene.handleEvent(wheel) && ok;
		}
#endif
		ok = scene.selectedDetails.descriptionPage == inlinePageCount - 1 &&
			!scene.selectedDetails.descriptionLines.empty() &&
			scene.selectedDetails.descriptionLines.back() == u8"这是正文最后一行。" &&
			listUnchanged() && ok;
		ok = capture("inline-last") && ok;
#ifdef __MOBILE__
		const auto tap = [&](const Rect& area)
		{
			const int x = area.x + area.w / 2;
			const int y = area.y + area.h / 2;
			const EventTouchID touchId = 57;
			engine->pushEvent(AEvent(ET_FINGERDOWN, touchId, x, y, false));
			engine->pushEvent(AEvent(ET_FINGERUP, touchId, x, y, false));
			scene.allHandleEvents();
		};
		const bool wasRunning = scene.logicRunning;
		tap(entry->rect);
		ok = verify(scene.resourceList->visible && scene.resourceList->activated && scene.logicRunning == wasRunning &&
			scene.selectedDetails.descriptionPage == inlinePageCount - 1 && listUnchanged(),
			"tapping the selected card's description keeps the inline page and list visible") && ok;
#endif
		dragDescriptionThumb(false);
		ok = driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_NORTH) &&
			scene.focusManager.getFocusedNodeId() == "resource-description" &&
			scene.resourceList->visible && scene.resourceList->activated &&
			scene.selectedDetails.descriptionPage == 0 && listUnchanged() && ok;
		ok = capture("first") && ok;
		const auto prompt = scene.controllerPromptOptions();
		ok = scene.shouldShowControllerPrompts() &&
			scene.descriptionScrollbar->visible &&
			scene.descriptionScrollbar->rect.y + scene.descriptionScrollbar->rect.h <= prompt.y && ok;
		const Rect inlineTrack = scene.descriptionScrollbar->rect;
		const int inlineTextWidth = scene.selectedDetails.descriptionWidth;
		dragDescriptionThumb(true);
		ok = verify(scene.selectedDetails.descriptionPage == inlinePageCount - 1 &&
			scene.descriptionScrollbar->rect.y == inlineTrack.y &&
			scene.descriptionScrollbar->rect.h == inlineTrack.h && listUnchanged(),
			"the thumb reaches the last page and keeps its track when controller prompts hide") && ok;
		dragDescriptionThumb(false);
		ok = scene.selectedDetails.descriptionPage == 0 && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
		ok = verify(scene.selectedDetails.descriptionPage == 1 && scene.descriptionScrollbar->getPosition() == 1 &&
			listUnchanged(), "D-pad takes over from the thumb and moves the description scrollbar") && ok;
		driver.pulseAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MIN);
		ok = verify(scene.selectedDetails.descriptionPage == 0 && scene.descriptionScrollbar->getPosition() == 0 &&
			listUnchanged(), "left trigger takes the description back to the start") && ok;
		driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
		ok = scene.selectedDetails.descriptionPage == 1 && listUnchanged() && ok;
		for (int page = 0; page < inlinePageCount; ++page)
		{
			ok = scene.handleUIAction(UIAction::PageNext) && ok;
		}
		ok = scene.selectedDetails.descriptionPage == inlinePageCount - 1 && listUnchanged() && ok;
		driver.pulseAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MIN);
		ok = scene.selectedDetails.descriptionPage == inlinePageCount - 1 &&
			scene.descriptionScrollbar->getPosition() == inlinePageCount - 1 && listUnchanged() && ok;
		ok = capture("last") && ok;
		ok = driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_EAST) &&
			scene.focusManager.getFocusedNodeId() == "resource-list" &&
			scene.selectedDetails.descriptionPage == inlinePageCount - 1 && listUnchanged() && ok;
		const int descriptionX = inlineArea.x + inlineArea.w / 2;
		const int descriptionY = inlineArea.y + inlineArea.h / 2;
		engine->pushEvent(AEvent(ET_FINGERDOWN, 58, descriptionX, descriptionY, false));
		scene.allHandleEvents();
		ok = verify(scene.descriptionTouchId == 58, "the description owns a swipe that starts in its text") && ok;
		scene.setMainControlsAvailable(false);
		scene.setMainControlsAvailable(true);
		engine->pushEvent(AEvent(ET_FINGERUP, 58, descriptionX, descriptionY + 48, false));
		scene.allHandleEvents();
		ok = verify(scene.selectedDetails.descriptionPage == inlinePageCount - 1,
			"a dialog transition cancels a pending description swipe") && ok;
		scene.selectedDetails.description = u8"只有一页。";
		scene.selectedDetails.descriptionWidth = 0;
		drawResourceSelection(scene);
		ok = verify(scene.selectedDetails.descriptionPageCount == 1 &&
			!scene.descriptionScrollbar->visible &&
			scene.selectedDetails.descriptionWidth == inlineTextWidth &&
			scene.inlineDescriptionArea.x + inlineTextWidth < inlineTrack.x &&
			scene.descriptionScrollbar->rect.x == inlineTrack.x,
			"a one-page description keeps the same text width and leaves the scrollbar column empty") && ok;
		scene.selectedDetails = previousDetails;
		ok = capture("returned") && ok;
		const int listScroll = firstVisible < scene.resourceList->getMaximumFirstVisibleIndex() ? 1 : -1;
#ifdef __MOBILE__
		swipe(scene.resourceListArea, -listScroll * scene.resourceList->itemHeight);
		ok = scene.resourceList->getFirstVisibleIndex() == firstVisible + listScroll && ok;
#else
		AEvent listWheel(ET_MOUSEWHEEL, listScroll,
			scene.resourceListArea.x + 1, scene.resourceListArea.y + 1, false);
		ok = scene.handleEvent(listWheel) &&
			scene.resourceList->getFirstVisibleIndex() == firstVisible + listScroll && ok;
#endif
		scene.resourceList->scrollToFirstIndex(firstVisible);
		scene.resourceList->setSelectedIndex(selected);
		const int expected = (selected + scene.resourceList->getVisibleItemCount()) %
			static_cast<int>(scene.resourceEntries.size());
		driver.pulseAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MIN);
		ok = scene.resourceList->getSelectedIndex() == expected && ok;
		scene.resourceList->setSelectedIndex(selected);
		scene.resourceList->ensureSelectedVisible();
		return ok;
	}

	static ControllerPromptDrawOptions resourcePromptOptions(const ResourceSelectScene& scene)
	{
		return scene.controllerPromptOptions();
	}

	static std::vector<Rect> resourceExternalLinkRects(const ResourceSelectScene& scene)
	{
		std::vector<Rect> result;
		for (const auto& button : scene.externalLinkButtons)
		{
			result.push_back(button->rect);
		}
		return result;
	}

	static bool dispatchControllerHelpEvent(
		ControllerHelpOverlay& overlay,
		AEvent event)
	{
		return static_cast<Element&>(overlay).handleEvent(event);
	}

	static bool controllerHelpIsRunning(
		const ControllerHelpOverlay& overlay)
	{
		return overlay.logicRunning;
	}

	static void resizeElementTree(Element& root, int width, int height)
	{
		root.resizeAll(width, height);
	}

	static bool prepareOrdinaryChoice(
		ChooseMenu& menu,
		const std::string& message,
		const std::vector<std::string>& options,
		const std::vector<bool>& visibleOptions)
	{
		ChooseMenu::SelectionConfiguration configuration;
		configuration.message = message;
		configuration.options = options;
		configuration.visibleOptions = visibleOptions;
		return menu.prepareSelection(configuration);
	}

	static bool prepareChoosePlus(
		ChooseMenu& menu,
		const std::string& message,
		const std::vector<std::string>& options,
		const std::vector<bool>& visibleOptions)
	{
		ChooseMenu::SelectionConfiguration configuration;
		configuration.message = message;
		configuration.options = options;
		configuration.visibleOptions = visibleOptions;
		configuration.choosePlus = true;
		configuration.speakerName = "Controller Test";
		configuration.dialogPosition = 0;
		return menu.prepareSelection(configuration);
	}

	static bool prepareMultipleChoice(
		ChooseMenu& menu,
		const std::string& message,
		const std::vector<std::string>& options,
		const std::vector<bool>& visibleOptions,
		int columnCount,
		int selectionCount)
	{
		ChooseMenu::SelectionConfiguration configuration;
		configuration.message = message;
		configuration.options = options;
		configuration.visibleOptions = visibleOptions;
		configuration.multiple = true;
		configuration.columnCount = columnCount;
		configuration.selectionCount = selectionCount;
		return menu.prepareSelection(configuration);
	}

	static PElement focusedTitleControl(const Title& title)
	{
		return title.focusManager.getFocusedElement();
	}

	static bool clickTitleAt(Title& title, Point point, bool touch)
	{
		Engine* engine = Engine::getInstance();
		title.result = erNone;
		title.setRunning(true);
		if (!touch)
		{
			engine->pushEvent(AEvent(ET_MOUSEMOTION, TOUCH_MOUSEID, point.x, point.y, false));
		}
		engine->pushEvent(AEvent(touch ? ET_FINGERDOWN : ET_MOUSEDOWN,
			touch ? 86 : MBC_MOUSE_LEFT, point.x, point.y, false));
		engine->pushEvent(AEvent(touch ? ET_FINGERUP : ET_MOUSEUP,
			touch ? 86 : MBC_MOUSE_LEFT, point.x, point.y, false));
		title.allHandleEvents();
		return (title.result & erExit) != 0;
	}

	static void previewTitlePointerEvent(Title& title, AEvent event)
	{
		title.onPreviewPointerEvent(event);
	}

	static const std::vector<AspectFitPointerRipple>& titlePointerRipples(
		const Title& title)
	{
		return title.pointerRipples;
	}

	static void removeExpiredTitlePointerRipples(Title& title)
	{
		title.removeExpiredPointerRipples();
	}

	static bool titleDrawsChildAfterComposition(
		const Title& title, const PElement& child)
	{
		return title.shouldDrawChildAfterComposition(child);
	}

	static std::shared_ptr<FadeMask> titleLoadingFadeMask(const Title& title)
	{
		return title.loadingFadeMask;
	}

	static std::shared_ptr<SystemNotice> titleSystemNotice(const Title& title)
	{
		return title.systemNotice;
	}

	static void showTitleSceneFailureNotice(
		Title& title,
		const std::string& failureMessage,
		int saveIndex,
		bool newGame,
		bool initializationFailure)
	{
		title.showSceneFailureNotice(
			failureMessage,
			saveIndex,
			newGame,
			initializationFailure);
	}

	static std::shared_ptr<Weather> titleWeather(const Title& title)
	{
		return title.weather;
	}

    static bool titleTeamFrame(TitleTeam& page, int width, int height, const std::string& artifact, bool defaults)
    {
        bool ok = true;
        const auto verify = [&](bool value, const char* message)
        { if (!value) { std::cerr << "FAIL U3-A4 runtime " << width << "x" << height << ": " << message << std::endl; ok = false; } };
        setLogicalSize(width,height); page.updateTextLayout(); page.setTime(1000);
        if (defaults)
        {
            const Rect expected = width == 640 ? Rect{45,34,574,378} : width == 1280 ? Rect{91,51,1147,567} : Rect{68,38,860,425};
            verify(page.textRect.x == expected.x && page.textRect.y == expected.y && page.textRect.w == expected.w && page.textRect.h == expected.h,
                "missing or invalid optional fields retain the legacy responsive rectangles");
            verify(page.displayLayout.panelColor == 0xF5080A0E && page.textFontSize == (height < 540 ? 22 : 26), "legacy background/font");
        }
        const int maximum = std::max(0,static_cast<int>(page.wrappedTeamInfoLines.size())-page.visibleLineCount);
        AEvent wheel(ET_MOUSEWHEEL,100000,0,0,false); verify(page.onHandleEvent(wheel) && page.firstVisibleLine == maximum,"wheel clamps to final line");
        if (maximum > 0 && page.teamInfoText.find("END-MARKER") != std::string::npos)
            verify(page.wrappedTeamInfoLines.back().find("END-MARKER") != std::string::npos,"long UTF-8 final marker belongs to last page");
        page.onHandleUIAction(UIAction::NavigateUp); verify(page.firstVisibleLine == std::max(0,maximum-1),"existing controller line step");
        AEvent top(ET_MOUSEWHEEL,-100000,0,0,false); page.onHandleEvent(top); verify(page.firstVisibleLine == 0,"scroll clamps at start after resize");
        AEvent down(ET_FINGERDOWN,123,page.textRect.x+2,page.textRect.y+20,false);
        AEvent motion(ET_FINGERMOTION,123,page.textRect.x+2,page.textRect.y-100,false);
        verify(page.onHandleEvent(down) && page.onHandleEvent(motion),"software touch drag uses the production event path");
        page.onPointerInteractionCanceled(123); verify(page.activePointer == TOUCH_UNTOUCHEDID,"pointer cancellation keeps lifecycle contract");
        page.firstVisibleLine = 0;
        auto* engine = Engine::getInstance(); engine->renderClear(0,0,0,255); page.onDrawEnd();
        auto pixels = make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));
        const Rect panel = page.displayLayout.panel;
        Uint8 r=0,g=0,b=0,a=0;
        verify(pixels && SDL_ReadSurfacePixel(pixels.get(),panel.x+3,panel.y+3,&r,&g,&b,&a),"actual TitleTeam frame can be read");
        const unsigned int color = page.displayLayout.panelColor;
        const int alpha = static_cast<int>(color>>24);
        verify(std::abs(static_cast<int>(r)-static_cast<int>((color>>16)&255)*alpha/255)<=2
            && std::abs(static_cast<int>(g)-static_cast<int>((color>>8)&255)*alpha/255)<=2
            && std::abs(static_cast<int>(b)-static_cast<int>(color&255)*alpha/255)<=2,"configured background reaches actual composited pixels");
        int glyphPixels=0;
        if (pixels) for (int y=std::max(0,page.textRect.y); y<std::min(pixels->h,page.textRect.y+page.textFontSize*2);++y)
            for (int x=std::max(0,page.textRect.x);x<std::min(pixels->w,page.textRect.x+page.textRect.w);++x)
            { Uint8 rr=0,gg=0,bb=0,aa=0; if(SDL_ReadSurfacePixel(pixels.get(),x,y,&rr,&gg,&bb,&aa) && (std::abs(rr-r)>12 || std::abs(gg-g)>12 || std::abs(bb-b)>12)) ++glyphPixels; }
        verify(glyphPixels>10,"real cached UTF-8 glyphs are visible inside the authored body");
        if (!artifact.empty() && pixels) verify(IMG_SavePNG(pixels.get(),artifact.c_str()),"representative actual frame saved");
        if (maximum > 0 && page.teamInfoText.find("END-MARKER") != std::string::npos)
        {
            page.firstVisibleLine=maximum;engine->renderClear(0,0,0,255);page.onDrawEnd();
            auto last=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));
            const int y=page.textRect.y+(static_cast<int>(page.wrappedTeamInfoLines.size())-maximum-1)*(page.textFontSize+page.textLineGap);
            int ink=0;
            if(last) for(int yy=y;yy<std::min(last->h,y+page.textFontSize);++yy)
                for(int xx=page.textRect.x;xx<std::min(last->w,page.textRect.x+page.textRect.w);++xx)
                { Uint8 rr=0,gg=0,bb=0,aa=0;if(SDL_ReadSurfacePixel(last.get(),xx,yy,&rr,&gg,&bb,&aa)&&(std::abs(rr-r)>12||std::abs(gg-g)>12||std::abs(bb-b)>12)) ++ink; }
            verify(y+page.textFontSize<=page.textRect.y+page.textRect.h && ink>8,"last-page marker is actually drawn within the body height");
            if(!artifact.empty()&&last)
            {
                auto path=std::filesystem::u8path(artifact);path.replace_filename(std::filesystem::u8path(path.stem().u8string()+"-last.png"));
                verify(IMG_SavePNG(last.get(),path.u8string().c_str()),"last-page software frame saved");
            }
        }
        return ok;
    }
    static bool titleTeamCloseHit(TitleTeam& page)
    {
        page.logicRunning = true;
        AEvent event(ET_MOUSEDOWN,MBC_MOUSE_LEFT,page.closeRect.x+page.closeRect.w/2,page.closeRect.y+page.closeRect.h/2,false);
        return page.onHandleEvent(event) && !page.logicRunning;
    }
    static bool titleTeamAuthoredStyles(const TitleTeam& page)
    {
        return page.displayLayout.panelColor == 0xAA145078 && page.textFontSize == 28 && page.textLineGap == 8
            && page.displayLayout.body.w == 450 && page.closeRect.w == 124 && page.displayLayout.hintFont == 16
            && page.displayLayout.closeBackground == 0xDC235A37;
    }
    static bool titleTeamMatchesEditorPreview(const TitleTeam& page, int width, int height, const std::filesystem::path& expectedFile)
    {
        std::ifstream input(expectedFile);
        int viewportWidth=0,viewportHeight=0;
        Rect panel{},body{},close{};Point hint{};
        const auto same=[](const Rect& first,const Rect& second)
        { return first.x==second.x&&first.y==second.y&&first.w==second.w&&first.h==second.h; };
        while(input>>viewportWidth>>viewportHeight>>panel.x>>panel.y>>panel.w>>panel.h
            >>body.x>>body.y>>body.w>>body.h>>close.x>>close.y>>close.w>>close.h>>hint.x>>hint.y)
        {
            if(viewportWidth!=width||viewportHeight!=height) continue;
            return same(page.displayLayout.panel,panel)&&same(page.displayLayout.body,body)
                &&same(page.displayLayout.close,close)&&page.displayLayout.hint.x==hint.x&&page.displayLayout.hint.y==hint.y;
        }
        return false;
    }
    static bool titleTeamVideoDrawsNoText(TitleTeam& page)
    {
        if (!page.onInitial() || !isVideoOnlyTitleTeam(page)) return false;
        Engine::getInstance()->renderClear(70,80,90,255);page.onDrawEnd();
        auto pixels=make_shared_surface(SDL_RenderReadPixels(Engine::renderer.load(),nullptr));
        Uint8 r=0,g=0,b=0,a=0;
        return pixels && SDL_ReadSurfacePixel(pixels.get(),3,3,&r,&g,&b,&a) && r==70 && g==80 && b==90;
    }

	static bool prepareVideoTitleTeam(TitleTeam& titleTeam)
	{
		return titleTeam.onInitial();
	}

	static bool isVideoOnlyTitleTeam(const TitleTeam& titleTeam)
	{
		return titleTeam.vp != nullptr
			&& titleTeam.vp->drawFullScreen
			&& titleTeam.teamInfoText.empty()
			&& titleTeam.children.size() == 1;
	}

	static bool isFullScreenVideoAndTextTitleTeam(const TitleTeam& titleTeam)
	{
		return titleTeam.vp != nullptr
			&& titleTeam.vp->drawFullScreen
			&& !titleTeam.teamInfoText.empty()
			&& titleTeam.children.size() == 1;
	}

	static bool isTitleTeamRunning(const TitleTeam& titleTeam)
	{
		return titleTeam.logicRunning;
	}

	static bool dispatchTitleTeamKey(TitleTeam& titleTeam, int key)
	{
		AEvent event(ET_KEYDOWN, key, 0, 0, false);
		return titleTeam.onHandleEvent(event);
	}

	static void updateTitleTeam(TitleTeam& titleTeam)
	{
		titleTeam.onUpdate();
	}

	static unsigned char titleTeamFadeAlpha(
		unsigned char maximumAlpha,
		unsigned long elapsedMilliseconds)
	{
		return TitleTeam::fadeInTextureAlpha(
			maximumAlpha, elapsedMilliseconds);
	}

	static PElement focusedSaveLoadControl(const SaveLoad& saveLoad)
	{
		return saveLoad.focusManager.getFocusedElement();
	}

	static PElement focusedYesNoControl(const YesNo& yesNo)
	{
		return yesNo.focusManager.getFocusedElement();
	}

	static std::string focusedChoice(const ChooseMenu& menu)
	{
		return menu.focusManager.getFocusedNodeId();
	}

	static bool focusChoice(ChooseMenu& menu, const std::string& id)
	{
		return menu.focusManager.focusNode(id);
	}

	static bool dispatchChoiceKeyboardFrame(
		ChooseMenu& menu,
		int key,
		bool includeSyntheticMouseRefresh = false,
		bool repeat = false)
	{
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		AEvent keyDown(ET_KEYDOWN, key, 0, 0, repeat);
		engine->pushEvent(keyDown);
		if (includeSyntheticMouseRefresh)
		{
			if (menu.choiceButtons.empty()
				|| menu.choiceButtons.front() == nullptr)
			{
				return false;
			}
			const Rect& pointerRect = menu.choiceButtons.front()->rect;
			AEvent syntheticMouseRefresh(
				ET_MOUSEMOTION,
				TOUCH_MOUSEID,
				pointerRect.x + std::max(1, pointerRect.w / 2),
				pointerRect.y + std::max(1, pointerRect.h / 2),
				false,
				true);
			engine->pushEvent(syntheticMouseRefresh);
		}
		menu.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool choiceNavigationIndicatorMatchesFocus(
		const ChooseMenu& menu)
	{
		auto focusedButton = std::dynamic_pointer_cast<ChooseTextButton>(
			menu.focusManager.getFocusedElement());
		if (!menu.keyboardNavigationIndicatorVisible
			|| focusedButton == nullptr
			|| !focusedButton->isNavigationHighlighted()
			|| focusedButton->isFocused())
		{
			return false;
		}
		std::vector<const ChooseTextButton*> visited;
		int highlightedCount = 0;
		auto inspect =
			[&visited, &highlightedCount](
				const std::shared_ptr<ChooseTextButton>& button)
			{
				if (button == nullptr
					|| std::find(visited.begin(), visited.end(), button.get())
						!= visited.end())
				{
					return;
				}
				visited.push_back(button.get());
				if (button->isNavigationHighlighted())
				{
					highlightedCount++;
				}
			};
		for (const auto& button : menu.choiceButtons)
		{
			inspect(button);
		}
		inspect(menu.previousPageButton);
		inspect(menu.nextPageButton);
		inspect(menu.multipleClearButton);
		inspect(menu.multipleConfirmButton);
		return highlightedCount == 1;
	}

	static bool focusedChoiceIsSelectedAndNavigationHighlighted(
		const ChooseMenu& menu)
	{
		auto focusedButton = std::dynamic_pointer_cast<ChooseTextButton>(
			menu.focusManager.getFocusedElement());
		return focusedButton != nullptr
			&& focusedButton->isSelected()
			&& focusedButton->isNavigationHighlighted()
			&& !focusedButton->isFocused();
	}

	static bool choiceNavigationIndicatorVisible(const ChooseMenu& menu)
	{
		return menu.keyboardNavigationIndicatorVisible;
	}

	static bool dispatchChoicePointerFrame(
		ChooseMenu& menu, bool synthetic)
	{
		if (menu.choiceButtons.empty() || menu.choiceButtons.front() == nullptr)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		const Rect& pointerRect = menu.choiceButtons.front()->rect;
		AEvent pointerMotion(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			pointerRect.x + std::max(1, pointerRect.w / 2),
			pointerRect.y + std::max(1, pointerRect.h / 2),
			false,
			synthetic);
		engine->pushEvent(pointerMotion);
		menu.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool dispatchChoiceResizeFrame(
		ChooseMenu& menu, int width, int height)
	{
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		engine->setWindowSize(width, height);
		engine->pushEvent(AEvent(
			ET_WINDOWRESIZE, 0, width, height, false));
		menu.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool choiceSessionActive(const ChooseMenu& menu)
	{
		return menu.visible && menu.isInSelecting;
	}

	static int currentPageIndex(const ChooseMenu& menu)
	{
		return menu.currentPageIndex;
	}

	static int currentPageCount(const ChooseMenu& menu)
	{
		return menu.currentPageCount;
	}

	static std::vector<std::string> currentChoiceIds(const ChooseMenu& menu)
	{
		std::vector<std::string> ids;
		for (const auto& button : menu.choiceButtons)
		{
			if (button != nullptr && button->visible && button->activated)
			{
				ids.push_back("choice-" + std::to_string(button->index));
			}
		}
		return ids;
	}

	static void prepareResourceSelection(
		ResourceSelectScene& scene, int width, int height)
	{
		scene.freeResource();
		scene.rect = { 0, 0, width, height };
		scene.updateLayout(width, height);
		scene.createControls();
		scene.buildResourceList();
		scene.configureFocus();
	}

	static bool prepareProductionResourceSelection(ResourceSelectScene& scene)
	{
		ResourceManager::instance().setActiveResourcePack(0);
		return scene.onInitial();
	}

	static bool automaticCatalogCheckStarted(
		const ResourceSelectScene& scene)
	{
		return scene.catalogCheckState !=
			ResourceSelectScene::CatalogCheckState::NotChecked;
	}

	static int selectedResourceIndex(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			? scene.resourceList->getSelectedIndex() : -1;
	}

	static std::string selectedResourceGameId(const ResourceSelectScene& scene)
	{
		const int selected = selectedResourceIndex(scene);
		return selected >= 0 && selected < static_cast<int>(scene.resourceEntries.size())
			? scene.resourceEntries[selected].gameId : std::string();
	}

	static int selectedResourceDetailIndex(
		const ResourceSelectScene& scene)
	{
		return scene.selectedDetails.packIndex;
	}

	static bool resourceDetailMatchesSelection(
		const ResourceSelectScene& scene, int selectedIndex)
	{
		return scene.selectedDetails.packIndex == selectedIndex;
	}

	static std::string selectedResourceDescription(
		const ResourceSelectScene& scene)
	{
		return scene.selectedDetails.description;
	}

	static bool selectedResourceDetailsContainSecondaryMetadata(
		const ResourceSelectScene& scene,
		const ResourceManager::ResourcePack& pack)
	{
		const std::string expectedId = pack.manifest.id.empty()
			? std::string(u8"未声明") : pack.manifest.id;
		const std::string expectedReleaseDate =
			pack.manifest.releaseMetadata.releaseDate.empty()
				? std::string(u8"未声明")
				: pack.manifest.releaseMetadata.releaseDate;
		return scene.selectedDetails.resourceId == expectedId
			&& scene.selectedDetails.releaseDate == expectedReleaseDate
			&& !scene.selectedDetails.runStatus.empty()
			&& scene.selectedDetails.wasRecentlySelected
				== pack.wasRecentlySelected;
	}

	static bool selectedResourceDescriptionLoadedFromPack(
		const ResourceSelectScene& scene)
	{
		return scene.selectedDetails.descriptionLoadedFromPack;
	}

	static bool selectedResourceUsesCoverPlaceholder(
		const ResourceSelectScene& scene)
	{
		return !scene.selectedDetails.coverLoadedFromPack;
	}

	static bool resourceDetailsUseWideLayout(
		const ResourceSelectScene& scene)
	{
		return scene.wideDetailLayout;
	}

	static Rect resourceDetailRect(const ResourceSelectScene& scene)
	{
		return scene.detailArea;
	}

	static Rect resourceCoverRect(const ResourceSelectScene& scene)
	{
		return scene.coverArea;
	}

	static bool resourceHeaderActionsAreLarge(
		const ResourceSelectScene& scene)
	{
		if (scene.exitButton == nullptr || scene.cheatHelpButton == nullptr ||
			scene.checkUpdatesButton == nullptr ||
			scene.saveManagementButton == nullptr)
		{
			return false;
		}
		const Rect& exitRect = scene.exitButton->rect;
		const Rect& cheatHelpRect = scene.cheatHelpButton->rect;
		const Rect& saveManagementRect = scene.saveManagementButton->rect;
		const Rect& checkUpdatesRect = scene.checkUpdatesButton->rect;
#if !defined(__MOBILE__)
		if (scene.displaySettingsButton == nullptr)
		{
			return false;
		}
		const Rect& displaySettingsRect = scene.displaySettingsButton->rect;
#endif
		const Rect titleRect = scene.getHeaderTitleRect();
		const int rightInset =
			scene.panelX + scene.panelWidth
			- (exitRect.x + exitRect.w);
		const int leftInset = cheatHelpRect.x - scene.panelX;
		const bool compact = scene.panelWidth < 664;
		const int buttonCount = 5;
		const int gap = compact ? 6 : 10;
		const int expectedButtonWidth = std::min(
			compact ? 88 : 108,
			std::max(1,
				(scene.contentWidth - gap * (buttonCount - 1)) / buttonCount));
		const int expectedCheckButtonWidth = compact || scene.compactMobileLayout
			? expectedButtonWidth : 128;
		const int expectedFontSize = compact ? 12 : 17;
		const Rect externalLinkRect = scene.getExternalLinkRect(0);
		return exitRect.w == expectedButtonWidth
			&& exitRect.h == 36
			&& exitRect.h == externalLinkRect.h
			&& rightInset == scene.panelPadding
			&& leftInset == scene.panelPadding
			&& cheatHelpRect.w == exitRect.w
			&& cheatHelpRect.h == exitRect.h
			&& cheatHelpRect.y == exitRect.y
			&& saveManagementRect.w == exitRect.w
			&& saveManagementRect.h == exitRect.h
			&& saveManagementRect.y == exitRect.y
			&& checkUpdatesRect.w == expectedCheckButtonWidth
			&& checkUpdatesRect.h == exitRect.h
			&& checkUpdatesRect.y == exitRect.y
			&& scene.exitButton->getFontSize() == expectedFontSize
			&& scene.cheatHelpButton->getFontSize() == expectedFontSize
			&& scene.saveManagementButton->getFontSize() == expectedFontSize
			&& scene.checkUpdatesButton->getFontSize() == expectedFontSize
			&& cheatHelpRect.x + cheatHelpRect.w <= saveManagementRect.x
#if !defined(__MOBILE__)
			&& displaySettingsRect.w == exitRect.w
			&& displaySettingsRect.h == exitRect.h
			&& displaySettingsRect.y == exitRect.y
			&& scene.displaySettingsButton->getFontSize() == expectedFontSize
			&& saveManagementRect.x + saveManagementRect.w <=
				displaySettingsRect.x
			&& displaySettingsRect.x + displaySettingsRect.w <=
				checkUpdatesRect.x
#else
			&& saveManagementRect.x + saveManagementRect.w <=
				checkUpdatesRect.x
#endif
			&& checkUpdatesRect.x + checkUpdatesRect.w <= exitRect.x
			&& titleRect.x == scene.panelX + scene.panelPadding
			&& titleRect.w > 0
			&& titleRect.x + titleRect.w <=
				scene.panelX + scene.panelPadding + scene.contentWidth
			&& titleRect.y + titleRect.h <= exitRect.y
			&& exitRect.y + exitRect.h < scene.startY;
	}

	static bool presentProgramUpdateAction(ResourceSelectScene& scene)
	{
		OnlineUpdate::ProgramPackage package;
		package.target = JxqyBuildVersion::ProgramUpdateTarget;
		package.versionText = "9.9.0-test";
		package.version = ModRelease::parseSemanticVersion(
			package.versionText).version;
		package.artifactPath = "program/test.zip";
		package.artifactSize = 1024;
		package.crc32Hex = "00000000";
		scene.onlineApplicationCatalog.programPackages.emplace(
			package.target, std::move(package));
		scene.catalogCheckState = ResourceSelectScene::CatalogCheckState::Ready;
		scene.refreshCheckUpdatesButton();
		scene.updateLayout(scene.rect.w, scene.rect.h);
		scene.configureFocus();
		return scene.checkUpdatesButton != nullptr &&
			scene.checkUpdatesButton->visible &&
			scene.checkUpdatesButton->activated &&
			scene.programActionButton != nullptr &&
			scene.programActionButton->visible &&
			scene.programActionButton->activated;
	}

	static bool programActionStaysHiddenDuringModalRefresh(
		ResourceSelectScene& scene)
	{
		if (!presentProgramUpdateAction(scene))
		{
			return false;
		}
		scene.showCheatHelp(false);
		scene.refreshCheckUpdatesButton();
		const bool hiddenDuringModal = scene.cheatHelpVisible &&
			scene.programActionButton != nullptr &&
			!scene.programActionButton->visible &&
			!scene.programActionButton->activated;
		scene.hideCheatHelp(false);
		bool hiddenDuringExternalDialog = true;
#if defined(__ANDROID__) || \
	defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
		scene.showExternalResourceDialog(false);
		scene.refreshCheckUpdatesButton();
		hiddenDuringExternalDialog = scene.externalResourceDialogVisible &&
			!scene.programActionButton->visible &&
			!scene.programActionButton->activated;
		scene.hideExternalResourceDialog(false);
#endif
		return hiddenDuringModal && hiddenDuringExternalDialog &&
			scene.programActionButton->visible &&
			scene.programActionButton->activated;
	}

	static bool completeAutomaticProgramUpdateCheck(
		ResourceSelectScene& scene,
		const std::string& onlineVersion,
		bool expectDialog)
	{
		OnlineUpdate::ProgramPackage package;
		package.target = JxqyBuildVersion::ProgramUpdateTarget;
		package.versionText = onlineVersion;
		package.version = ModRelease::parseSemanticVersion(
			package.versionText).version;
		package.artifactPath = "program/test.zip";
		package.artifactSize = 1024;
		package.crc32Hex = "00000000";
		package.releaseNotes = "Current-platform program update fixture";
		const std::string expectedReleaseNotes = package.releaseNotes;
		OnlineUpdate::ProgramPackage otherPlatformPackage = package;
		otherPlatformPackage.target = package.target == "windows"
			? "linux" : "windows";
		otherPlatformPackage.releaseNotes =
			"Other-platform program update fixture";

		scene.catalogCheckWorkerResult =
			std::make_shared<ResourceSelectScene::CatalogCheckWorkerResult>();
		auto& application = scene.catalogCheckWorkerResult->application;
		application.configured = true;
		application.downloadAttempted = true;
		application.download.status =
			OnlineUpdate::HttpsDownloadStatus::Success;
		application.sources.catalogUrls = {
			"https://updates.example.test/application/catalog.ini" };
		application.parse.catalog.programPackages.emplace(
			package.target, std::move(package));
		application.parse.catalog.programPackages.emplace(
			otherPlatformPackage.target, std::move(otherPlatformPackage));
		GameLoading::ExclusiveLoadingCompletion completion;
		completion.taskResult = GameLoading::LoadingTaskResult::success();
		scene.finishOnlineCatalogCheck(completion);

		const bool manualActionRemainsAvailable =
			scene.programActionButton != nullptr &&
			scene.programActionButton->visible &&
			scene.programActionButton->activated;
		const bool waitingForPresentation =
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			scene.programUpdateDialogPending == expectDialog;
		scene.presentPendingProgramUpdateDialog();
		if (!expectDialog)
		{
			return manualActionRemainsAvailable && waitingForPresentation &&
				!scene.programUpdateDialogPending &&
				scene.resourceInstallDialogState ==
					ResourceSelectScene::ResourceInstallDialogState::Hidden;
		}
		return manualActionRemainsAvailable && waitingForPresentation &&
			!scene.programUpdateDialogPending &&
			scene.resourceInstallOperation ==
				ResourceSelectScene::ResourceInstallOperation::ProgramDownload &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Confirming &&
			scene.resourceInstallPrimaryButton != nullptr &&
			scene.resourceInstallPrimaryButton->visible &&
			scene.resourceInstallPrimaryButton->activated &&
			scene.resourceInstallSecondaryButton != nullptr &&
			scene.resourceInstallSecondaryButton->visible &&
			scene.resourceInstallSecondaryButton->activated &&
			scene.pendingResourceInstall.requestedGameId ==
				JxqyBuildVersion::ProgramUpdateTarget &&
			scene.pendingResourceInstall.items.size() == 1 &&
			scene.pendingResourceInstall.items.front().releaseNotes ==
				expectedReleaseNotes &&
			focusedResourceControl(scene) == "install-secondary";
	}

	static bool presentCurrentOnlineProgramDownload(ResourceSelectScene& scene)
	{
		OnlineUpdate::ProgramPackage package;
		package.target = JxqyBuildVersion::ProgramUpdateTarget;
		package.versionText = JxqyBuildVersion::EngineVersion;
		package.version = ModRelease::parseSemanticVersion(
			package.versionText).version;
		package.artifactPath = "program/current.zip";
		package.artifactSize = 1024;
		package.crc32Hex = "00000000";
		scene.onlineApplicationCatalog.programPackages.emplace(
			package.target, std::move(package));
		scene.catalogCheckState = ResourceSelectScene::CatalogCheckState::Ready;
		scene.refreshCheckUpdatesButton();
		const bool actionStarted = activateProgramUpdate(scene);
		return actionStarted &&
			scene.catalogCheckState ==
				ResourceSelectScene::CatalogCheckState::Ready &&
			scene.catalogCheckRunner == nullptr;
	}

	static bool programUpdateActionIsContained(
		const ResourceSelectScene& scene)
	{
		if (scene.checkUpdatesButton == nullptr ||
			scene.programActionButton == nullptr ||
			scene.cheatHelpButton == nullptr)
		{
			return false;
		}
		const Rect& check = scene.checkUpdatesButton->rect;
		const Rect& program = scene.programActionButton->rect;
		if (scene.compactMobileLayout)
		{
			const Rect& save = scene.saveManagementButton->rect;
			return program.w > 0 && program.h > 0 &&
				program.y == check.y && program.h == check.h &&
				save.x + save.w <= program.x &&
				program.x + program.w <= check.x &&
				scene.programActionButton->getFontSize() ==
					scene.checkUpdatesButton->getFontSize();
		}
		return program.w > 0 && program.h > 0 &&
			program.x >= scene.panelX + scene.panelPadding &&
			program.x + program.w <=
				scene.panelX + scene.panelWidth - scene.panelPadding &&
			check.y + check.h <= program.y &&
			program.y + program.h < scene.startY;
	}

	static bool activateProgramUpdate(ResourceSelectScene& scene)
	{
		scene.catalogStatusText.clear();
		scene.activateProgramActionButton();
		return scene.catalogCheckState ==
				ResourceSelectScene::CatalogCheckState::Ready &&
			scene.catalogCheckRunner == nullptr &&
			(scene.resourceInstallOperation ==
					ResourceSelectScene::ResourceInstallOperation::ProgramDownload ||
				!scene.catalogStatusText.empty());
	}

	static bool activateProgramUpdateWithPointer(ResourceSelectScene& scene)
	{
		scene.catalogStatusText.clear();
		return dispatchResourceControlClickAcrossLayout(
				scene, scene.programActionButton, false) &&
			scene.resourceInstallOperation ==
				ResourceSelectScene::ResourceInstallOperation::ProgramDownload &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Confirming;
	}

	static bool navigateResourceSelectionToUpdate(
		ResourceSelectScene& scene)
	{
		if (!scene.handleUIAction(UIAction::NavigateRight))
		{
			return false;
		}
		if (focusedResourceControl(scene) == "resource-remove" &&
			!scene.handleUIAction(UIAction::NavigateRight))
		{
			return false;
		}
		if (focusedResourceControl(scene) == "save-management" &&
			!scene.handleUIAction(UIAction::NavigateRight))
		{
			return false;
		}
		if (focusedResourceControl(scene) == "display-settings" &&
			!scene.handleUIAction(UIAction::NavigateRight))
		{
			return false;
		}
		return focusedResourceControl(scene) == "check-updates";
	}

#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
	static bool settingsCacheCleanupIsUsable(ResourceSelectScene& scene)
	{
		const auto root = makeUniqueTestDirectory("jxqy-settings-cache-cleanup");
		const auto assets = root / "assets";
		const auto update = assets / ".jxqy-update";
		const auto programCache = root / "bin" / ".jxqy-program-update";
		const auto write = [](const std::filesystem::path& path)
		{
			std::filesystem::create_directories(path.parent_path());
			std::ofstream(path, std::ios::binary) << "keep";
		};
		const std::vector<std::filesystem::path> protectedFiles = {
			assets / "game" / "resource.bin", root / "save" / "game.ini",
			root / "bin" / "live-program.bin", root / "other-download.zip"
		};
		std::filesystem::create_directories(assets);
		const auto previousRoot = ResourceManagerPolicyTestAccess::exchangeWritableResourceCollectionRoot(
			assets.generic_u8string());
		scene.showDisplaySettings(false);
		bool ok = scene.displaySettingsClearCacheButton && scene.displaySettingsClearCacheButton->visible;
		scene.clearDownloadCache();
		ok = scene.displaySettingsStatusText.find(u8"缓存已清理") != std::string::npos && ok;
		for (const auto& path : protectedFiles) write(path);
		write(update / "downloads" / "active-resource.part");
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Downloading;
		scene.clearDownloadCache();
		ok = std::filesystem::exists(update / "downloads" / "active-resource.part") &&
			scene.displaySettingsStatusText.find(u8"请先结束") != std::string::npos && ok;
		scene.resourceInstallDialogState = ResourceSelectScene::ResourceInstallDialogState::Hidden;
		for (int input = 0; input < 3; input++)
		{
			write(update / "downloads" / "unfinished-resource.part");
			write(update / "current" / "archives" / "resource.zip");
			write(update / "current" / "prepared" / "uninstalled.bin");
			write(programCache / "download" / "old-version.zip");
			if (input < 2)
			{
				ok = clickControl(scene, scene.displaySettingsClearCacheButton, input == 1) && ok;
			}
			else
			{
				ok = scene.focusManager.focusNode("display-settings-clear-cache") &&
					scene.handleUIAction(UIAction::Confirm) && ok;
			}
			ok = !std::filesystem::exists(update) && !std::filesystem::exists(programCache) &&
				scene.displaySettingsStatusText.find(u8"缓存已清理") != std::string::npos && ok;
		}
		write(update / "downloads" / "resource.part");
		write(update / "current" / "install.ini");
		write(update / "current" / "previous" / "recovery.bin");
		scene.clearDownloadCache();
		ok = std::filesystem::exists(update / "current" / "install.ini") &&
			std::filesystem::exists(update / "current" / "previous" / "recovery.bin") &&
			!std::filesystem::exists(update / "downloads") &&
			scene.displaySettingsStatusText.find(u8"失败") != std::string::npos && ok;
		for (const auto& path : protectedFiles)
		{
			std::ifstream stream(path, std::ios::binary);
			ok = std::string(std::istreambuf_iterator<char>(stream), {}) == "keep" && ok;
		}
		ok = scene.handleUIAction(UIAction::Cancel) && !scene.displaySettingsClearCacheButton->visible && ok;
		ResourceManagerPolicyTestAccess::exchangeWritableResourceCollectionRoot(previousRoot);
		std::filesystem::remove_all(root);
		return ok;
	}
#endif

	static bool displaySettingsPageIsUsable(ResourceSelectScene& scene)
	{
#if defined(__MOBILE__)
		if (scene.displaySettingsButton == nullptr)
		{
			return false;
		}
		scene.showDisplaySettings(true);
		return scene.displaySettingsVisible && scene.displaySettingsNextButtons[4] != nullptr &&
			scene.displaySettingsNextButtons[4]->visible && scene.displaySettingsNextButtons[0] == nullptr &&
			scene.handleUIAction(UIAction::Cancel) && !scene.displaySettingsVisible;
#else
		if (scene.displaySettingsButton == nullptr)
		{
			return false;
		}
		const std::vector<DesktopDisplayInfo> availableDisplays =
			Engine::getInstance()->getDesktopDisplays();
		if (!availableDisplays.empty())
		{
			if (!scene.handleUIAction(UIAction::NavigateUp) ||
			focusedResourceControl(scene) != "check-updates" ||
			!scene.handleUIAction(UIAction::NavigateLeft) ||
			focusedResourceControl(scene) != "display-settings" ||
			!scene.handleUIAction(UIAction::Confirm))
			{
				return false;
			}
		}
		else
		{
			DesktopDisplayInfo testDisplay;
			testDisplay.name = "Test Display";
			testDisplay.desktopWidth = 1920;
			testDisplay.desktopHeight = 1080;
			testDisplay.usableWidth = 1920;
			testDisplay.usableHeight = 1040;
			testDisplay.fullscreenResolutions =
			{
				{ 640, 480 }, { 1280, 720 }, { 1920, 1080 }
			};
			scene.desktopDisplays = { testDisplay };
			scene.pendingDisplaySettings = {};
			scene.displaySettingsVisible = true;
			scene.setMainControlsAvailable(false);
			scene.refreshDisplaySettingsOptions();
			scene.setDisplaySettingsControlsVisible(true);
			scene.updateDisplaySettingsControlLayout();
			scene.focusManager.focusNode("display-settings-next-1");
		}
		if (!scene.displaySettingsVisible || scene.resourceList == nullptr ||
			scene.resourceList->visible || scene.desktopDisplays.empty() ||
			scene.displayResolutionOptions.empty() ||
			(focusedResourceControl(scene) != "display-settings-next-0" &&
				focusedResourceControl(scene) != "display-settings-next-1") ||
			scene.displaySettingsApplyButton == nullptr ||
			!scene.displaySettingsApplyButton->visible ||
			scene.pendingDisplaySettings.width < 640 ||
			scene.pendingDisplaySettings.height < 480)
		{
			return false;
		}
		for (int row = 0; row < 4; row++)
		{
			if (scene.displaySettingsPreviousButtons[row] == nullptr ||
				scene.displaySettingsNextButtons[row] == nullptr ||
				!scene.displaySettingsPreviousButtons[row]->visible ||
				!scene.displaySettingsNextButtons[row]->visible)
			{
				return false;
			}
		}
		scene.pendingDisplaySettings.fullScreenMode = FullScreenMode::window;
		scene.pendingDisplaySettings.fullScreenSolutionMode =
			FullScreenSolutionMode::original;
		scene.cycleDisplaySetting(1, 1);
		if (scene.pendingDisplaySettings.fullScreenMode !=
				FullScreenMode::windowFullScreen ||
			scene.pendingDisplaySettings.fullScreenSolutionMode !=
				FullScreenSolutionMode::adjust)
		{
			return false;
		}
		scene.cycleDisplaySetting(3, 1);
		if (scene.pendingDisplaySettings.fullScreenSolutionMode !=
			FullScreenSolutionMode::forceToUseSetting)
		{
			return false;
		}
		scene.cycleDisplaySetting(3, -1);
		if (scene.pendingDisplaySettings.fullScreenSolutionMode !=
			FullScreenSolutionMode::adjust)
		{
			return false;
		}
		return scene.handleUIAction(UIAction::Cancel) &&
			!scene.displaySettingsVisible && scene.resourceList->visible &&
			focusedResourceControl(scene) == "display-settings";
#endif
	}

#if !defined(__MOBILE__)
	static bool displaySettingsUseSelectedDisplayModes(ResourceSelectScene& scene)
	{
		const DesktopDisplayResolution custom{ 1100, 550 };
		const DesktopDisplayResolution preset{ 1280, 720 };
		const DesktopDisplayResolution firstNative{ 1920, 1080 };
		const DesktopDisplayResolution secondNative{ 2560, 1600 };
		scene.desktopDisplays =
		{
			{ 0, "First Display", 1920, 1080, 1920, 1040,
				{ { 640, 480 }, { 1366, 768 }, firstNative } },
			{ 1, "Second Display", 2560, 1600, 2560, 1560,
				{ { 640, 480 }, preset, { 1920, 1200 }, secondNative } }
		};
		scene.pendingDisplaySettings = {};
		scene.pendingDisplaySettings.width = custom.width;
		scene.pendingDisplaySettings.height = custom.height;
		scene.rebuildDisplayResolutionOptions();
		const auto& options = scene.displayResolutionOptions;
		if (std::count(options.begin(), options.end(), DesktopDisplayResolution{ 1366, 768 }) != 1 ||
			std::count(options.begin(), options.end(), firstNative) != 1 ||
			std::count(options.begin(), options.end(), preset) != 1 ||
			std::count(options.begin(), options.end(), custom) != 1 ||
			std::count(options.begin(), options.end(), secondNative) != 0)
		{
			return false;
		}

		scene.pendingDisplaySettings.displayIndex = 1;
		scene.pendingDisplaySettings.fullScreenMode = FullScreenMode::windowFullScreen;
		scene.rebuildDisplayResolutionOptions();
		if (std::count(options.begin(), options.end(), secondNative) != 1 ||
			std::count(options.begin(), options.end(), preset) != 1 ||
			std::count(options.begin(), options.end(), DesktopDisplayResolution{ 1366, 768 }) != 0)
		{
			return false;
		}

		scene.pendingDisplaySettings.fullScreenMode = FullScreenMode::fullScreen;
		scene.rebuildDisplayResolutionOptions();
		return options == scene.desktopDisplays[1].fullscreenResolutions;
	}
#endif

	static bool applyOnlineCatalog(
		ResourceSelectScene& scene,
		OnlineUpdate::Catalog catalog)
	{
		scene.onlineCatalog = std::move(catalog);
		scene.catalogCheckState =
			ResourceSelectScene::CatalogCheckState::Ready;
		scene.buildResourceList();
		scene.configureFocus();
		return scene.resourceList != nullptr;
	}

	static int resourceEntryCount(const ResourceSelectScene& scene)
	{
		return static_cast<int>(scene.resourceEntries.size());
	}

	static int resourceEntryLocalPackIndex(
		const ResourceSelectScene& scene, int entryIndex)
	{
		return entryIndex >= 0 &&
			entryIndex < static_cast<int>(scene.resourceEntries.size())
			? scene.resourceEntries[entryIndex].localPackIndex
			: -1;
	}

	static int resourceEntryIndexByGameId(
		const ResourceSelectScene& scene, const std::string& gameId)
	{
		const std::string foldedGameId = OnlineUpdate::foldGameId(gameId);
		for (int index = 0;
			index < static_cast<int>(scene.resourceEntries.size()); index++)
		{
			if (OnlineUpdate::foldGameId(
					scene.resourceEntries[index].gameId) == foldedGameId)
			{
				return index;
			}
		}
		return -1;
	}

	static ResourceSelectScene::ResourceSelectionEntry resourceEntry(
		const std::string& gameId,
		int localPackIndex = -1,
		bool wasRecentlySelected = false)
	{
		ResourceSelectScene::ResourceSelectionEntry entry;
		entry.localPackIndex = localPackIndex;
		entry.gameId = gameId;
		entry.wasRecentlySelected = wasRecentlySelected;
		return entry;
	}

	static bool resourceEntryOrderMatches(
		const ResourceSelectScene& scene,
		const std::vector<std::string>& expectedOrder)
	{
		if (scene.resourceEntries.size() != expectedOrder.size())
		{
			return false;
		}
		for (std::size_t index = 0; index < expectedOrder.size(); index++)
		{
			if (scene.resourceEntries[index].gameId != expectedOrder[index])
			{
				return false;
			}
		}
		return true;
	}

	static bool localResourcesUsePreferredDisplayOrder()
	{
		ResourceSelectScene scene;
		scene.resourceEntries =
		{
			resourceEntry("A_MOD", 0),
			resourceEntry("XJXQY", 1),
			resourceEntry("YYCS", 2),
			resourceEntry("yycs_player_revision", 6),
			resourceEntry("RECENT_MOD", 3, true),
			resourceEntry("jxqy2", 4),
			resourceEntry("Z_MOD", 5)
		};

		scene.sortResourceEntriesByDisplayOrder(0);
		return resourceEntryOrderMatches(
			scene,
			{
				"RECENT_MOD",
				"jxqy2",
				"YYCS",
				"XJXQY",
				"yycs_player_revision",
				"A_MOD",
				"Z_MOD"
			});
	}

	static bool mergedResourcesUsePreferredDisplayOrder()
	{
		ResourceSelectScene scene;
		scene.resourceEntries =
		{
			resourceEntry("INSTALLED_MOD", 0),
			resourceEntry("Z_MOD"),
			resourceEntry("XJXQY"),
			resourceEntry("A_MOD"),
			resourceEntry("jxqy2"),
			resourceEntry("YYCS")
		};

		scene.sortResourceEntriesAfterCatalogMerge(1);
		const bool installedFirst = resourceEntryOrderMatches(
			scene,
			{
				"INSTALLED_MOD",
				"jxqy2",
				"YYCS",
				"XJXQY",
				"Z_MOD",
				"A_MOD"
			});
		scene.resourceEntries.insert(scene.resourceEntries.begin(), resourceEntry("RECENT_MOD", 1, true));
		scene.resourceEntries.push_back(resourceEntry("YYCS_PLAYER_REVISION"));
		scene.sortResourceEntriesAfterCatalogMerge(2);
		return installedFirst && resourceEntryOrderMatches(scene,
			{ "RECENT_MOD", "jxqy2", "YYCS", "XJXQY", "YYCS_PLAYER_REVISION",
				"INSTALLED_MOD", "Z_MOD", "A_MOD" });
	}

	static bool presentResourceConfigurationError(
		ResourceSelectScene& scene)
	{
		if (scene.resourceList == nullptr)
		{
			return false;
		}
		ResourceSelectScene::ResourceSelectionEntry entry;
		entry.title = "broken-resource";
		entry.configurationError = true;
		entry.configurationErrorText =
			u8"无法读取有效的 game_profile.ini";
		scene.resourceEntries = {entry};
		ResourcePackCardContent card;
		card.title = entry.title;
		card.authorAndVersion = u8"资源配置错误 · 不能进入";
		scene.resourceList->setItems({card});
		scene.resourceList->setSelectedIndex(0);
		scene.updateSelectedResourceDetails(0);
		return scene.selectedDetails.runStatus ==
				u8"资源配置错误，不能进入" &&
			!scene.selectedDetails.onlineAvailable &&
			(scene.onlineActionButton == nullptr ||
				!scene.onlineActionButton->visible);
	}

	static bool configurationErrorCannotEnter(
		ResourceSelectScene& scene)
	{
		scene.setRunning(true);
		scene.confirmSelection();
		return scene.logicRunning &&
			scene.catalogStatusText.find(u8"资源配置错误") !=
				std::string::npos;
	}

	static void confirmSelectedResource(ResourceSelectScene& scene)
	{
		scene.confirmSelection();
	}

	static bool selectedResourceHasOnlineVersion(
		const ResourceSelectScene& scene,
		const std::string& version,
		bool onlineOnly)
	{
		return scene.selectedDetails.onlineAvailable &&
			scene.selectedDetails.onlineOnly == onlineOnly &&
			scene.selectedDetails.onlineVersion == version;
	}

	static bool selectedResourceMatchesOnlineVersion(
		const ResourceSelectScene& scene)
	{
		if (!scene.selectedDetails.onlineVersionMatches ||
			scene.resourceList == nullptr)
		{
			return false;
		}
		const int selectedIndex = scene.resourceList->getSelectedIndex();
		const std::string expectedAuthor = scene.selectedDetails.author.empty()
			? std::string(u8"作者：未声明") : scene.selectedDetails.author;
		return selectedIndex >= 0 &&
			selectedIndex < static_cast<int>(scene.resourceList->cards.size()) &&
			scene.resourceList->cards[selectedIndex] != nullptr &&
			scene.selectedDetails.runStatus.find(u8"已与线上版本一致") !=
				std::string::npos &&
			scene.resourceList->cards[selectedIndex]->content.authorAndVersion.find(
				expectedAuthor) != std::string::npos &&
			scene.resourceList->cards[selectedIndex]->content.authorAndVersion.find(
				u8"线上") == std::string::npos;
	}

	static bool resourceOnlineActionIsAvailable(
		const ResourceSelectScene& scene)
	{
		return scene.onlineActionButton != nullptr &&
			scene.onlineActionButton->visible &&
			 scene.onlineActionButton->activated;
	}

	static bool selectedResourceRunStatusContains(
		const ResourceSelectScene& scene,
		const std::string& text)
	{
		return scene.selectedDetails.runStatus.find(text) != std::string::npos;
	}

	static bool selectedResourceNeedsContinueUpdate(
		const ResourceSelectScene& scene)
	{
		return scene.selectedDetails.hasPendingOnlineArtifacts &&
			scene.selectedDetails.runStatus.find(
				u8"资源内容仍需更新") != std::string::npos &&
			resourceOnlineActionIsAvailable(scene);
	}

	static bool selectedResourceKeepsNewerLocalVersion(
		const ResourceSelectScene& scene)
	{
		return scene.selectedDetails.localVersionNewerThanOnline &&
			scene.selectedDetails.hasPendingOnlineArtifacts &&
			scene.selectedDetails.runStatus.find(u8"本地版本较新") !=
				std::string::npos &&
			resourceOnlineActionIsAvailable(scene);
	}

	static bool resourceRemovalRequiresExplicitSaveChoice(
		ResourceSelectScene& scene)
	{
		scene.resourceInstallOperation =
			ResourceSelectScene::ResourceInstallOperation::ResourceRemoval;
		scene.resourceInstallDialogState =
			ResourceSelectScene::ResourceInstallDialogState::Confirming;
		scene.pendingResourceRemoval = {};
		scene.pendingResourceRemoval.status =
			ResourceManager::ResourceRemovalStatus::Success;
		ResourceManager::ResourceRemovalEntry entry;
		entry.gameId = "TEST";
		entry.name = "Test Resource";
		entry.saveNamespace = "test";
		entry.saveExists = true;
		scene.pendingResourceRemoval.entries.push_back(std::move(entry));
		scene.pendingResourceRemovalSavePolicy =
			ResourceManager::ResourceRemovalSavePolicy::Unselected;
		scene.setMainControlsAvailable(false);
		scene.refreshResourceInstallDialogControls();
		const bool initiallyUnselected =
			scene.resourceInstallPrimaryButton != nullptr &&
			scene.resourceInstallPrimaryButton->visible &&
			!scene.resourceInstallPrimaryButton->activated &&
			scene.resourceInstallPreviousPageButton != nullptr &&
			scene.resourceInstallPreviousPageButton->visible &&
			scene.resourceInstallPreviousPageButton->activated &&
			scene.resourceInstallNextPageButton != nullptr &&
			scene.resourceInstallNextPageButton->visible &&
			scene.resourceInstallNextPageButton->activated;
		scene.moveResourceInstallConfirmationPage(-1);
		const bool explicitChoiceEnablesConfirmation =
			scene.pendingResourceRemovalSavePolicy ==
				ResourceManager::ResourceRemovalSavePolicy::Delete &&
			scene.resourceInstallPrimaryButton->activated;
		scene.dismissResourceInstallDialog();
		return initiallyUnselected && explicitChoiceEnablesConfirmation &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Hidden;
	}

	static bool meteredDownloadRequiresSecondConfirmation(
		ResourceSelectScene& scene)
	{
		scene.resourceInstallOperation =
			ResourceSelectScene::ResourceInstallOperation::OnlineDownload;
		scene.resourceInstallDialogState =
			ResourceSelectScene::ResourceInstallDialogState::Confirming;
		scene.pendingResourceInstall.collectionRoot.clear();
		scene.pendingDownloadUsesMeteredNetwork = true;
		scene.pendingMeteredDownloadConfirmed = false;
		scene.refreshResourceInstallDialogControls();
		scene.activateResourceDialogPrimary();
		const bool firstClickOnlyWarns =
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Confirming &&
			scene.pendingMeteredDownloadConfirmed &&
			scene.resourceInstallRunner == nullptr;
		scene.activateResourceDialogSecondary();
		const bool backReturnsToFirstConfirmation =
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Confirming &&
			!scene.pendingMeteredDownloadConfirmed;
		scene.dismissResourceInstallDialog();
		return firstClickOnlyWarns && backReturnsToFirstConfirmation;
	}

	static bool beginSelectedResourceDownloadConfirmation(
		ResourceSelectScene& scene)
	{
		scene.beginResourceDownloadConfirmation();
		return scene.resourceInstallDialogState ==
			ResourceSelectScene::ResourceInstallDialogState::Confirming;
	}

	static bool confirmInstalledUpdateScope(ResourceSelectScene& scene, const std::string& gameId)
	{
		if (scene.installedUpdateCount != 1) return false;
		scene.activateCheckUpdatesButton();
		const auto& batch = scene.pendingResourceInstall;
		const bool confirmed = scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Confirming &&
			batch.updateInstalled && batch.targets.size() == 1 &&
			batch.items.size() == 1 && batch.targets.front().gameId == gameId && batch.items.front().downloadSize == 256 &&
			batch.totalDownloadBytes == 256 && batch.items.front().incrementalChainStartIndex == 1 &&
			scene.resourceInstallRunner == nullptr && scene.resourceInstallBackButton->visible;
		if (!confirmed) return false;
		const auto first = batch.items.front();
		scene.pendingResourceInstall.items.resize(20, first);
		scene.refreshResourceInstallDialogControls();
		const int visibleCount = scene.resourceInstallItemsPerPage();
		scene.moveResourceInstallConfirmationPage(1);
		const bool paged = visibleCount > 1 && visibleCount < 20 && scene.resourceInstallConfirmationPage == 1 &&
			scene.resourceInstallPreviousPageButton->activated;
		scene.activateResourceDialogSecondary();
		return paged && scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			scene.focusManager.getFocusedNodeId() == "check-updates";
	}

	static bool importedPackageUsesStableDirectory(const ResourceSelectScene& scene)
	{
		OnlineUpdate::ImportedResourcePackageMetadata package;
		package.gameId = "IMPORTED_MOD_1_03";
		package.installDirectory = "imported_mod";
		package.displayVersion = "1.03";
		package.minimumEngineVersion = "1.0.6";
		ResourceSelectScene::ResourceInstallConfirmation confirmation;
		std::string error;
		const bool prepared = scene.buildResourceImportConfirmation(package,
			ResourceSelectScene::ResourcePackageImportKind::Full, confirmation, error);
		if (!prepared || confirmation.targets.size() != 1 ||
			confirmation.targets.front().targetDirectoryName != "imported_mod")
		{
			return false;
		}
		package.installDirectory = "../outside";
		return !scene.buildResourceImportConfirmation(package,
			ResourceSelectScene::ResourcePackageImportKind::Full, confirmation, error);
	}

	static bool resourceInstallConfirmationContains(
		const ResourceSelectScene& scene,
		const std::string& gameId,
		const std::string& targetDirectoryName,
		bool replacing)
	{
		for (std::size_t index = 0;
			index < scene.pendingResourceInstall.targets.size() &&
				index < scene.pendingResourceInstall.items.size(); index++)
		{
			if (scene.pendingResourceInstall.targets[index].gameId == gameId &&
				scene.pendingResourceInstall.targets[index].targetDirectoryName ==
					targetDirectoryName &&
				scene.pendingResourceInstall.items[index].replacing == replacing)
			{
				return true;
			}
		}
		return false;
	}

	static int resourceInstallConfirmationItemCount(
		const ResourceSelectScene& scene)
	{
		return static_cast<int>(scene.pendingResourceInstall.items.size());
	}

	static bool resourceInstallConfirmationContainsReleaseNotes(
		const ResourceSelectScene& scene,
		const std::string& gameId,
		const std::string& releaseNotes)
	{
		for (std::size_t index = 0;
			index < scene.pendingResourceInstall.targets.size() &&
				index < scene.pendingResourceInstall.items.size(); index++)
		{
			if (scene.pendingResourceInstall.targets[index].gameId == gameId &&
				scene.pendingResourceInstall.items[index].releaseNotes ==
					releaseNotes)
			{
				return true;
			}
		}
		return false;
	}

	static bool resourceInstallConfirmationUsesOnePagePerItem(
		ResourceSelectScene& scene)
	{
		if (scene.pendingResourceInstall.items.size() < 2)
		{
			return false;
		}
		scene.resourceInstallConfirmationPage = 0;
		scene.moveResourceInstallConfirmationPage(1);
		const bool advancedOneItem =
			scene.resourceInstallConfirmationPage == 1;
		scene.moveResourceInstallConfirmationPage(-1);
		return advancedOneItem && scene.resourceInstallConfirmationPage == 0;
	}

	static bool resourceInstallConfirmationKind(
		const ResourceSelectScene& scene,
		bool installed,
		bool sameVersion,
		bool includesCommon)
	{
		return scene.pendingResourceInstall.requestedResourceInstalled ==
				installed &&
			scene.pendingResourceInstall.requestedVersionMatches == sameVersion &&
			scene.pendingResourceInstall.includesCommon == includesCommon;
	}

	static bool resourceInstallConfirmationUsesIncrementalOnly(
		const ResourceSelectScene& scene)
	{
		return scene.pendingResourceInstall.items.size() == 1 &&
			scene.pendingResourceInstall.items.front().artifactKind ==
				OnlineUpdate::ResourceDownloadPlan::ArtifactKind::Incremental;
	}

	static bool onlineVersionSelectionForcesFullPackage(
		ResourceSelectScene& scene)
	{
		return scene.beginResourceDownloadConfirmation() &&
			scene.pendingResourceInstall.requestedDownloadMode ==
				OnlineUpdate::RequestedResourceDownloadMode::ForceFullPackage &&
			!scene.pendingResourceInstall.items.empty() &&
			scene.pendingResourceInstall.items.front().artifactKind !=
				OnlineUpdate::ResourceDownloadPlan::ArtifactKind::Incremental;
	}

	static bool localEntryUpdatePromptIsVisible(
		const ResourceSelectScene& scene)
	{
		return scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Confirming &&
			scene.resourceInstallOperation ==
				ResourceSelectScene::ResourceInstallOperation::OnlineDownload &&
			scene.resourceUpdatePromptedByEntry &&
			scene.resourceInstallPrimaryButton != nullptr &&
			scene.resourceInstallPrimaryButton->visible &&
			scene.resourceInstallPrimaryButton->activated &&
			scene.resourceInstallSecondaryButton != nullptr &&
			scene.resourceInstallSecondaryButton->visible &&
			scene.resourceInstallSecondaryButton->activated;
	}

	static bool cancelLocalEntryUpdatePromptWithKeyboard(
		ResourceSelectScene& scene)
	{
		return dispatchResourceKeyboardFrame(scene, KEY_ESCAPE) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			scene.logicRunning;
	}

	static bool cancelLocalEntryUpdatePromptWithPointerAcrossFrames(
		ResourceSelectScene& scene, bool useTouch, int width, int height)
	{
		scene.onWindowResize(width, height);
		const auto control = entryUpdateBackButton(scene);
		if (control == nullptr || !control->visible || !control->activated)
		{
			return false;
		}
		const Rect dialog = scene.getResourceInstallDialogRect();
		const std::vector<Rect> actions = { scene.resourceInstallPrimaryButton->rect,
			scene.resourceInstallSecondaryButton->rect, control->rect };
		for (std::size_t index = 0; index < actions.size(); ++index)
		{
			const Rect& area = actions[index];
			if (area.w <= 0 || area.h <= 0 || area.x < dialog.x || area.y < dialog.y ||
				area.x + area.w > dialog.x + dialog.w || area.y + area.h > dialog.y + dialog.h ||
				(index > 0 && actions[index - 1].x + actions[index - 1].w >= area.x))
			{
				return false;
			}
		}
		const int selected = scene.resourceList->getSelectedIndex();
		const std::string activeRoot = File::getActiveResourceRoot();
		return dispatchResourceControlClickAcrossLayout(scene, control, useTouch) &&
			scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			scene.logicRunning && !scene.resourceUpdatePromptedByEntry && scene.resourceInstallRunner == nullptr &&
			scene.resourceList->visible && scene.resourceList->activated &&
			scene.resourceList->getSelectedIndex() == selected && File::getActiveResourceRoot() == activeRoot &&
			!control->visible && !control->activated;
	}

	static bool cancelLocalEntryUpdatePromptThroughFocusedBack(ResourceSelectScene& scene)
	{
		return dispatchResourceKeyboardFrame(scene, KEY_RIGHT) &&
			focusedResourceControl(scene) == "install-back" &&
			dispatchResourceKeyboardFrame(scene, KEY_RETURN) &&
			scene.resourceInstallDialogState == ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			scene.logicRunning && focusedResourceControl(scene) == "resource-list";
	}

	static bool activateLocalEntryUpdateWithKeyboardAcrossFrames(
		ResourceSelectScene& scene)
	{
		if (!dispatchResourceKeyboardFrame(scene, KEY_LEFT) ||
			focusedResourceControl(scene) != "install-primary")
		{
			return false;
		}
		scene.pendingResourceInstall.collectionRoot.clear();
		return dispatchResourceKeyboardFrame(scene, KEY_RETURN) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Failed;
	}

	static bool enterWithoutLocalUpdateWithTouchAcrossFrames(
		ResourceSelectScene& scene)
	{
		return dispatchResourceControlClickAcrossLayout(
				scene, scene.resourceInstallSecondaryButton, true) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			!scene.logicRunning;
	}

	static bool cancelResourceInstallConfirmation(
		ResourceSelectScene& scene)
	{
		scene.cancelResourceInstall();
		return scene.resourceInstallDialogState ==
			ResourceSelectScene::ResourceInstallDialogState::Hidden;
	}

	static bool rejectMissingStagedResourceActivation(
		ResourceSelectScene& scene)
	{
		scene.resourceInstallDialogState =
			ResourceSelectScene::ResourceInstallDialogState::Downloading;
		scene.resourceInstallWorkerResult =
			std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
		scene.resourceInstallWorkerResult->preparation.status =
			OnlineUpdate::ResourceDownloadPreparationStatus::Success;
		if (scene.pendingResourceInstall.includesCommon)
		{
			scene.resourceInstallWorkerResult->commonPreparation.status =
				OnlineUpdate::ResourceDownloadPreparationStatus::Success;
		}
		scene.resourceInstallWorkerResult->transaction.status =
			OnlineUpdate::ResourceInstallTransactionStatus::Success;
		GameLoading::ExclusiveLoadingCompletion completion;
		completion.taskResult = GameLoading::LoadingTaskResult::success();
		scene.finishResourceInstall(completion);
		return scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Failed &&
			scene.resourceInstallPrimaryButton != nullptr &&
			scene.resourceInstallPrimaryButton->visible &&
			scene.resourceInstallSecondaryButton != nullptr &&
				!scene.resourceInstallSecondaryButton->visible &&
			scene.resourceList != nullptr && !scene.resourceList->visible;
	}

	static bool presentCancelledResourceDownload(
		ResourceSelectScene& scene)
	{
		scene.resourceInstallDialogState =
			ResourceSelectScene::ResourceInstallDialogState::Downloading;
		scene.resourceInstallWorkerResult =
			std::make_shared<ResourceSelectScene::ResourceInstallWorkerResult>();
		scene.resourceInstallWorkerResult->preparation.status =
			OnlineUpdate::ResourceDownloadPreparationStatus::Cancelled;
		GameLoading::ExclusiveLoadingCompletion completion;
		completion.taskResult = GameLoading::LoadingTaskResult::cancellation();
		scene.finishResourceInstall(completion);
		return scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Hidden &&
			scene.resourceInstallPrimaryButton != nullptr &&
			!scene.resourceInstallPrimaryButton->visible &&
			scene.resourceInstallSecondaryButton != nullptr &&
			!scene.resourceInstallSecondaryButton->visible &&
			scene.resourceList != nullptr && scene.resourceList->visible;
	}

	static bool selectResourceEntry(ResourceSelectScene& scene, int index)
	{
		if (scene.resourceList == nullptr || index < 0 ||
			index >= static_cast<int>(scene.resourceEntries.size()))
		{
			return false;
		}
		scene.resourceList->setSelectedIndex(index);
		scene.resourceList->ensureSelectedVisible();
		scene.updateSelectedResourceDetails(index);
		return true;
	}

	static bool resourceCheatHelpVisible(
		const ResourceSelectScene& scene)
	{
		return scene.cheatHelpVisible;
	}

	static bool resourceCheatHelpIsModal(
		const ResourceSelectScene& scene)
	{
		const Rect dialogRect = scene.getCheatHelpDialogRect();
		const Rect closeButtonRect = scene.getCheatHelpCloseButtonRect();
		return scene.cheatHelpVisible
			&& scene.cheatHelpCloseButton != nullptr
			&& scene.cheatHelpCloseButton->visible
			&& scene.cheatHelpCloseButton->activated
			&& scene.resourceList != nullptr
			&& !scene.resourceList->visible
			&& !scene.resourceList->activated
			&& scene.exitButton != nullptr
			&& !scene.exitButton->visible
			&& !scene.exitButton->activated
			&& scene.cheatHelpButton != nullptr
			&& !scene.cheatHelpButton->visible
			&& !scene.cheatHelpButton->activated
			&& dialogRect.x >= 0
			&& dialogRect.y >= 0
			&& dialogRect.x + dialogRect.w <= scene.rect.w
			&& dialogRect.y + dialogRect.h <= scene.rect.h
			&& closeButtonRect.x >= dialogRect.x
			&& closeButtonRect.y >= dialogRect.y
			&& closeButtonRect.x + closeButtonRect.w
				<= dialogRect.x + dialogRect.w
			&& closeButtonRect.y + closeButtonRect.h
				<= dialogRect.y + dialogRect.h;
	}

	static bool resourceExternalFooterRowsDoNotOverlap(
		const ResourceSelectScene& scene)
	{
		if (scene.enableExternalButton == nullptr ||
			scene.externalLinkButtons.empty())
		{
			return false;
		}
		const auto overlaps = [](const Rect& left, const Rect& right)
		{
			return left.x < right.x + right.w &&
				left.x + left.w > right.x &&
				left.y < right.y + right.h &&
				left.y + left.h > right.y;
		};
		const Rect toggle = scene.getEnableExternalButtonRect();
		const Rect path = scene.getExternalResourcePathHintRect();
		const Rect credits = scene.getCreditsTextAreaRect();
		bool linksAreSeparate = true;
		for (int index = 0;
			index < static_cast<int>(scene.externalLinkButtons.size());
			index++)
		{
			const Rect link = scene.getExternalLinkRect(index);
			linksAreSeparate = linksAreSeparate &&
				!overlaps(toggle, link) &&
				!overlaps(path, link) &&
				!overlaps(credits, link);
		}
		return linksAreSeparate && !overlaps(toggle, path) &&
			!overlaps(toggle, credits) &&
			!overlaps(path, credits);
	}

	static bool resourceExternalLinksStayVisible(
		const ResourceSelectScene& scene)
	{
		if (scene.externalLinkButtons.size() != 4)
		{
			return false;
		}
		Rect previous = { 0, 0, 0, 0 };
		for (int index = 0;
			index < static_cast<int>(scene.externalLinkButtons.size());
			index++)
		{
			const auto& button = scene.externalLinkButtons[index];
			const Rect expected = scene.getExternalLinkRect(index);
			if (button == nullptr || !button->visible || !button->activated ||
				button->rect.x != expected.x || button->rect.y != expected.y ||
				button->rect.w != expected.w || button->rect.h != expected.h ||
				expected.w <= 0 || expected.h != 36 ||
				expected.x < scene.startX ||
				expected.x + expected.w > scene.startX + scene.contentWidth ||
				expected.y < scene.panelY ||
				expected.y + expected.h > scene.panelY + scene.panelHeight ||
				(index > 0 && previous.x + previous.w >= expected.x))
			{
				return false;
			}
			previous = expected;
		}
		return true;
	}

	static bool resourceExternalGuidanceIsReadable(
		const ResourceSelectScene& scene)
	{
		if (scene.enableExternalButton == nullptr)
		{
			return false;
		}
		const Rect button = scene.getEnableExternalButtonRect();
		const Rect instructions =
			scene.getExternalResourcePathHintRect();
		const Rect credits = scene.getCreditsTextAreaRect();
		if (scene.compactMobileLayout)
		{
			return button.w <= 220 && button.h == 34 &&
				scene.enableExternalButton->getFontSize() == 20 &&
				instructions.w == 0 && instructions.h == 0 &&
				credits.w == scene.contentWidth && credits.h == 30 &&
				credits.y + credits.h <= button.y;
		}
		return button.w <= 220 && button.h == 34 &&
			scene.enableExternalButton->getFontSize() == 20 &&
			instructions.h == 42 &&
			instructions.y + instructions.h <= button.y;
	}

	static bool resourceExternalDetailsRequireConfirmation(
		ResourceSelectScene& scene)
	{
		if (scene.enableExternalButton == nullptr ||
			scene.externalResourceConfirmButton == nullptr ||
			scene.externalResourceCancelButton == nullptr)
		{
			return false;
		}
		const bool enabledBefore = Config::externalResourcesEnabled;
		if (!dispatchResourceControlClickAcrossLayout(
			scene, scene.enableExternalButton, false))
		{
			return false;
		}
		const Rect dialog = scene.getExternalResourceDialogRect();
		const Rect confirm = scene.getExternalResourceConfirmButtonRect();
		const Rect cancel = scene.getExternalResourceCancelButtonRect();
		const bool opened = scene.externalResourceDialogVisible &&
			scene.externalResourceConfirmButton->visible &&
			scene.externalResourceConfirmButton->activated &&
			scene.externalResourceCancelButton->visible &&
			scene.externalResourceCancelButton->activated &&
			scene.resourceList != nullptr && !scene.resourceList->visible &&
			Config::externalResourcesEnabled == enabledBefore &&
			confirm.x >= dialog.x && confirm.y >= dialog.y &&
			confirm.x + confirm.w <= dialog.x + dialog.w &&
			confirm.y + confirm.h <= dialog.y + dialog.h &&
			cancel.x >= dialog.x && cancel.y >= dialog.y &&
			cancel.x + cancel.w <= dialog.x + dialog.w &&
			cancel.y + cancel.h <= dialog.y + dialog.h;
		scene.hideExternalResourceDialog(false);
		return opened && !scene.externalResourceDialogVisible &&
			scene.resourceList->visible &&
			Config::externalResourcesEnabled == enabledBefore;
	}

	static bool resourceExternalControlsDoNotOverlapContent(
		const ResourceSelectScene& scene)
	{
		if (scene.enableExternalButton == nullptr)
		{
			return false;
		}
		const auto overlaps = [](const Rect& left, const Rect& right)
		{
			return left.x < right.x + right.w &&
				left.x + left.w > right.x &&
				left.y < right.y + right.h &&
				left.y + left.h > right.y;
		};
		const Rect button = scene.getEnableExternalButtonRect();
		const Rect instructions =
			scene.getExternalResourcePathHintRect();
		return !overlaps(button, scene.resourceListArea) &&
			!overlaps(button, scene.detailArea) &&
			!overlaps(instructions, scene.resourceListArea) &&
			!overlaps(instructions, scene.detailArea);
	}

	static bool resourceExternalLayoutIsInsideViewport(
		const ResourceSelectScene& scene, int width, int height)
	{
		const auto isContained = [width, height](const Rect& rect)
		{
			return rect.x >= 0 && rect.y >= 0 &&
				rect.w >= 0 && rect.h >= 0 &&
				rect.x + rect.w <= width &&
				rect.y + rect.h <= height;
		};
		if (scene.enableExternalButton == nullptr ||
			scene.externalLinkButtons.empty())
		{
			return false;
		}
		const Rect panel =
		{
			scene.panelX,
			scene.panelY,
			scene.panelWidth,
			scene.panelHeight
		};
		bool linksAreContained = true;
		for (int index = 0;
			index < static_cast<int>(scene.externalLinkButtons.size());
			index++)
		{
			linksAreContained = linksAreContained &&
				isContained(scene.getExternalLinkRect(index));
		}
		return linksAreContained && isContained(panel) &&
			isContained(scene.resourceListArea) &&
			isContained(scene.detailArea) &&
			isContained(scene.getEnableExternalButtonRect()) &&
			isContained(scene.getExternalResourcePathHintRect()) &&
			isContained(scene.getCreditsTextAreaRect());
	}

	static bool resourceExternalPresentationIsDisabled(
		const ResourceSelectScene& scene)
	{
		return scene.externalResourcePresentationState ==
			ResourceSelectScene::ExternalResourcePresentationState::Disabled;
	}

	static bool resourceExternalPresentationIsWaiting(
		const ResourceSelectScene& scene)
	{
		return scene.externalResourcePresentationState ==
			ResourceSelectScene::ExternalResourcePresentationState::
				WaitingForPermission;
	}

	static bool resourceExternalPresentationRequiresPermission(
		const ResourceSelectScene& scene)
	{
		return scene.externalResourcePresentationState ==
			ResourceSelectScene::ExternalResourcePresentationState::
				PermissionRequired;
	}

	static bool beginExternalPermissionRequest(ResourceSelectScene& scene)
	{
		scene.toggleExternalResources();
		return scene.pendingExternalRescan;
	}

	static std::string externalResourceDirectoryHint(
		const ResourceSelectScene& scene)
	{
		return scene.externalResourceDirectoryPath;
	}

	static bool resourceSceneRunning(
		const ResourceSelectScene& scene)
	{
		return scene.logicRunning;
	}

	static bool discardResourceStartupPointerEvents(
		ResourceSelectScene& scene, int cardIndex)
	{
		if (!SDL_InitSubSystem(SDL_INIT_EVENTS))
		{
			return false;
		}
		bool ok = true;
		for (const Uint32 type :
			{ SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_UP,
				SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP,
				SDL_EVENT_QUIT, SDL_EVENT_WINDOW_RESIZED, SDL_EVENT_KEY_DOWN })
		{
			SDL_Event event = {};
			event.type = type;
			ok = SDL_PushEvent(&event) && ok;
		}
		scene.onRun();
		for (const Uint32 type :
			{ SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_UP,
				SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP })
		{
			ok = !SDL_HasEvent(type) && ok;
		}
		for (const Uint32 type :
			{ SDL_EVENT_QUIT, SDL_EVENT_WINDOW_RESIZED, SDL_EVENT_KEY_DOWN })
		{
			SDL_Event event = {};
			ok = SDL_PeepEvents(&event, 1, SDL_GETEVENT, type, type) == 1 && ok;
		}

		// A press during startup can still be held when the page becomes ready.
		SDL_Event touch = {};
		touch.type = SDL_EVENT_FINGER_DOWN;
		touch.tfinger.fingerID = 87;
		ok = SDL_PushEvent(&touch) && ok;
		scene.onRun();
		ok = !SDL_HasEvent(SDL_EVENT_FINGER_DOWN) && ok;
		touch.type = SDL_EVENT_FINGER_UP;
		ok = SDL_PushEvent(&touch) && ok;
		ok = SDL_PeepEvents(&touch, 1, SDL_GETEVENT,
			SDL_EVENT_FINGER_UP, SDL_EVENT_FINGER_UP) == 1 && ok;
		const auto& card = scene.resourceList->cards[cardIndex];
		Engine* engine = Engine::getInstance();
		engine->pushEvent(AEvent(ET_FINGERUP,
			static_cast<EventTouchID>(touch.tfinger.fingerID),
			card->rect.x + std::max(1, card->rect.w / 2),
			card->rect.y + std::max(1, card->rect.h / 2), false));
		scene.allHandleEvents();
		ok = engine->getEventCount() == 0 && scene.logicRunning && ok;
		SDL_QuitSubSystem(SDL_INIT_EVENTS);
		return ok;
	}

	static bool resourceCatalogStatusContains(
		const ResourceSelectScene& scene,
		const std::string& text)
	{
		return scene.catalogStatusText.find(text) != std::string::npos;
	}

	static bool dispatchRealResourceCardClick(
		ResourceSelectScene& scene, int cardIndex)
	{
		if (scene.resourceList == nullptr
			|| cardIndex < 0
			|| cardIndex >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[cardIndex] == nullptr)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		scene.resourceList->setSelectedIndex(cardIndex);
		scene.resourceList->ensureSelectedVisible();
		const auto& card = scene.resourceList->cards[cardIndex];
		const int pointerX = card->rect.x + std::max(1, card->rect.w / 2);
		const int pointerY = card->rect.y + std::max(1, card->rect.h / 2);
		engine->pushEvent(AEvent(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			pointerX,
			pointerY,
			false));
		engine->pushEvent(AEvent(
			ET_MOUSEDOWN,
			MBC_MOUSE_LEFT,
			pointerX,
			pointerY,
			false));
		engine->pushEvent(AEvent(
			ET_MOUSEUP,
			MBC_MOUSE_LEFT,
			pointerX,
			pointerY,
			false));
		scene.allHandleEvents();
		return engine->getEventCount() == 0
			&& scene.resourceList->getSelectedIndex() == cardIndex;
	}

	static bool dispatchResourceControlClick(
		ResourceSelectScene& scene,
		const std::shared_ptr<FlatTextButton>& control)
	{
		if (control == nullptr || !control->visible || !control->activated)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		const int pointerX = control->rect.x + std::max(1, control->rect.w / 2);
		const int pointerY = control->rect.y + std::max(1, control->rect.h / 2);
		engine->pushEvent(AEvent(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			pointerX,
			pointerY,
			false));
		engine->pushEvent(AEvent(
			ET_MOUSEDOWN,
			MBC_MOUSE_LEFT,
			pointerX,
			pointerY,
			false));
		engine->pushEvent(AEvent(
			ET_MOUSEUP,
			MBC_MOUSE_LEFT,
			pointerX,
			pointerY,
			false));
		scene.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool dispatchResourceControlClickAcrossLayout(
		ResourceSelectScene& scene,
		const std::shared_ptr<FlatTextButton>& control,
		bool useTouch)
	{
		if (control == nullptr || !control->visible || !control->activated)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		const int pointerX = control->rect.x + std::max(1, control->rect.w / 2);
		const int pointerY = control->rect.y + std::max(1, control->rect.h / 2);
		const EventTouchID pointerId = useTouch ? 83 : TOUCH_MOUSEID;
		if (!useTouch)
		{
			engine->pushEvent(AEvent(
				ET_MOUSEMOTION,
				TOUCH_MOUSEID,
				pointerX,
				pointerY,
				false));
		}
		engine->pushEvent(AEvent(
			useTouch ? ET_FINGERDOWN : ET_MOUSEDOWN,
			useTouch ? pointerId : MBC_MOUSE_LEFT,
			pointerX,
			pointerY,
			false));
		scene.allHandleEvents();
		if (engine->getEventCount() != 0 ||
			control->touchingDownID != pointerId)
		{
			return false;
		}

		// The production scene recalculates its layout between real pointer-down
		// and pointer-up frames. This catches refreshes that accidentally erase
		// an active button press before the release event arrives.
		scene.updateLayout(scene.rect.w, scene.rect.h);
		if (control->touchingDownID != pointerId)
		{
			return false;
		}
		engine->pushEvent(AEvent(
			useTouch ? ET_FINGERUP : ET_MOUSEUP,
			useTouch ? pointerId : MBC_MOUSE_LEFT,
			pointerX,
			pointerY,
			false));
		scene.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool confirmAutomaticProgramUpdateAcrossKeyboardFrames(
		ResourceSelectScene& scene)
	{
		scene.pendingResourceInstall.collectionRoot.clear();
		if (!dispatchResourceKeyboardFrame(scene, KEY_LEFT) ||
			scene.resourceInstallDialogState !=
				ResourceSelectScene::ResourceInstallDialogState::Confirming ||
			focusedResourceControl(scene) != "install-primary")
		{
			return false;
		}
		return dispatchResourceKeyboardFrame(scene, KEY_RETURN) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Failed;
	}

	static bool confirmAutomaticProgramUpdateWithTouchAcrossFrames(
		ResourceSelectScene& scene)
	{
		scene.pendingResourceInstall.collectionRoot.clear();
		scene.updateLayout(scene.rect.w, scene.rect.h);
		return dispatchResourceControlClickAcrossLayout(
				scene, scene.resourceInstallPrimaryButton, true) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Failed;
	}

	static bool cancelResourceInstallWithTouchAcrossLayout(
		ResourceSelectScene& scene)
	{
		return dispatchResourceControlClickAcrossLayout(
			 scene, scene.resourceInstallSecondaryButton, true) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Hidden;
	}

	static bool startInvalidResourceInstallWithMouseAcrossLayout(
		ResourceSelectScene& scene)
	{
		scene.pendingResourceInstall.collectionRoot.clear();
		return dispatchResourceControlClickAcrossLayout(
			 scene, scene.resourceInstallPrimaryButton, false) &&
			scene.resourceInstallDialogState ==
				ResourceSelectScene::ResourceInstallDialogState::Failed;
	}

	static bool openResourceCheatHelpWithPointer(
		ResourceSelectScene& scene)
	{
		return dispatchResourceControlClick(scene, scene.cheatHelpButton)
			&& scene.cheatHelpVisible;
	}

	static bool closeResourceCheatHelpWithPointer(
		ResourceSelectScene& scene)
	{
		return dispatchResourceControlClick(scene, scene.cheatHelpCloseButton)
			&& !scene.cheatHelpVisible;
	}

	static ResourcePackCardContent resourceCardContent(
		const ResourceSelectScene& scene, int index)
	{
		if (scene.resourceList == nullptr
			|| index < 0
			|| index >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[index] == nullptr)
		{
			return {};
		}
		return scene.resourceList->cards[index]->content;
	}

	static bool resourceCardShowsOnlineOnlyStatus(
		const ResourceSelectScene& scene, int index)
	{
		if (scene.resourceList == nullptr
			|| index < 0
			|| index >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[index] == nullptr)
		{
			return false;
		}
		const auto& card = scene.resourceList->cards[index];
		card->updateTextLayout(false, false);
		Rect badgeRect;
		return card->content.onlineOnly
			&& card->content.authorAndVersion.find(u8"未安装")
				!= std::string::npos
			&& card->getOnlineOnlyBadgeRect(badgeRect)
			&& badgeRect.x >= card->rect.x
			&& badgeRect.y >= card->rect.y
			&& badgeRect.x + badgeRect.w
				<= card->rect.x + card->rect.w
			&& badgeRect.y + badgeRect.h
				<= card->rect.y + card->rect.h;
	}

	static bool resourceDescriptionActionGeometryIsContained(
		const ResourceSelectScene& scene, int index, bool expectedVisible)
	{
		if (scene.resourceList == nullptr
			|| index < 0
			|| index >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[index] == nullptr)
		{
			return false;
		}
		const auto& card = scene.resourceList->cards[index];
		if (card->descriptionButton == nullptr)
		{
			return false;
		}
		if (!expectedVisible)
		{
			return !card->content.showDescriptionAction
				&& !card->descriptionButton->visible
				&& !card->descriptionButton->activated;
		}
		const Rect& buttonRect = card->descriptionButton->rect;
		return card->content.showDescriptionAction
			&& card->descriptionButton->visible
			&& card->descriptionButton->activated
			&& buttonRect.w >= 72
			&& buttonRect.h == 29
			&& buttonRect.x >= card->rect.x
			&& buttonRect.y >= card->rect.y
			&& buttonRect.x + buttonRect.w
				<= card->rect.x + card->rect.w
			&& buttonRect.y + buttonRect.h
				<= card->rect.y + card->rect.h;
	}

	static bool dispatchResourceDescriptionAction(
		ResourceSelectScene& scene, int cardIndex, bool useTouch)
	{
		if (scene.resourceList == nullptr
			|| cardIndex < 0
			|| cardIndex >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[cardIndex] == nullptr)
		{
			return false;
		}
		const auto& card = scene.resourceList->cards[cardIndex];
		if (card->descriptionButton == nullptr
			|| !card->descriptionButton->visible
			|| !card->descriptionButton->activated)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		ResourceManager& resourceManager = ResourceManager::instance();
		if (!resourceManager.setActiveResourcePack(0))
		{
			return false;
		}
		const std::string activeRootBefore =
			resourceManager.getActiveResourceRoot();
		scene.setRunning(true);
		const Rect buttonRect = card->descriptionButton->rect;
		const int pointerX =
			buttonRect.x + std::max(1, buttonRect.w / 2);
		const int pointerY =
			buttonRect.y + std::max(1, buttonRect.h / 2);
		const EventTouchID touchId = useTouch ? 57 : TOUCH_MOUSEID;
		const EventTouchID eventData = useTouch ? touchId : MBC_MOUSE_LEFT;
		scene.resourceList->setSelectedIndex(cardIndex == 0 ? 1 : 0);
		engine->pushEvent(AEvent(
			useTouch ? ET_FINGERDOWN : ET_MOUSEDOWN, eventData, pointerX, pointerY, false));
		engine->pushEvent(AEvent(
			useTouch ? ET_FINGERUP : ET_MOUSEUP, eventData, pointerX, pointerY, false));
		scene.allHandleEvents();
		return engine->getEventCount() == 0
			&& scene.logicRunning
			&& scene.resourceList->visible && scene.resourceList->activated
			&& resourceManager.getActiveResourceRoot()
				== activeRootBefore
			&& scene.resourceList->getSelectedIndex() == cardIndex
			&& scene.selectedDetails.packIndex == cardIndex
			&& scene.selectedDetails.descriptionPage == 0
			&& !scene.resourceList->listPointerDown
			&& !card->ownsPointerInteraction(touchId);
	}

	static bool dispatchCanceledResourceDescriptionGestures(
		ResourceSelectScene& scene, int cardIndex)
	{
		if (scene.resourceList == nullptr
			|| cardIndex <= 0
			|| cardIndex >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[cardIndex] == nullptr)
		{
			return false;
		}
		const auto& card = scene.resourceList->cards[cardIndex];
		if (card->descriptionButton == nullptr
			|| !card->descriptionButton->visible
			|| !card->descriptionButton->activated)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		ResourceManager& resourceManager = ResourceManager::instance();
		if (!resourceManager.setActiveResourcePack(0))
		{
			return false;
		}
		const std::string activeRootBefore =
			resourceManager.getActiveResourceRoot();
		const Rect buttonRect = card->descriptionButton->rect;
		const int buttonX =
			buttonRect.x + std::max(1, buttonRect.w / 2);
		const int buttonY =
			buttonRect.y + std::max(1, buttonRect.h / 2);
		auto resetPreview =
			[&scene]()
			{
				scene.resourceList->setSelectedIndex(0);
				scene.updateSelectedResourceDetails(0);
				scene.setRunning(true);
			};
		auto dispatch =
			[engine, &scene](std::initializer_list<AEvent> events)
			{
				for (AEvent event : events)
				{
					engine->pushEvent(event);
				}
				scene.allHandleEvents();
				return engine->getEventCount() == 0;
			};
		auto previewWasNotCommitted =
			[&scene, &resourceManager, &activeRootBefore]()
			{
				return scene.logicRunning
					&& scene.resourceList->getSelectedIndex() == 0
					&& scene.selectedDetails.packIndex == 0
					&& !scene.resourceList->listPointerDown
					&& resourceManager.getActiveResourceRoot()
						== activeRootBefore;
			};

		resetPreview();
		const EventTouchID releaseOutsideTouch = 58;
		bool ok = dispatch(
		{
			AEvent(ET_FINGERDOWN, releaseOutsideTouch,
				buttonX, buttonY, false),
			AEvent(ET_FINGERUP, releaseOutsideTouch,
				card->rect.x - 8, card->rect.y - 8, false)
		}) && previewWasNotCommitted()
			&& !card->ownsPointerInteraction(releaseOutsideTouch);

		resetPreview();
		const EventTouchID canceledTouch = 59;
		ok = dispatch(
		{
			AEvent(ET_FINGERDOWN, canceledTouch,
				buttonX, buttonY, false),
			AEvent(ET_FINGERCANCEL, canceledTouch,
				buttonX, buttonY, false)
		}) && previewWasNotCommitted()
			&& !card->ownsPointerInteraction(canceledTouch) && ok;

		resetPreview();
		const EventTouchID draggedTouch = 60;
		const int draggedY =
			buttonRect.y + buttonRect.h + 20;
		ok = dispatch(
		{
			AEvent(ET_FINGERDOWN, draggedTouch,
				buttonX, buttonY, false),
			AEvent(ET_FINGERMOTION, draggedTouch,
				buttonX, draggedY, false),
			AEvent(ET_FINGERUP, draggedTouch,
				buttonX, draggedY, false)
		}) && previewWasNotCommitted()
			&& !card->ownsPointerInteraction(draggedTouch) && ok;

		resetPreview();
		const EventTouchID firstTouch = 61;
		const EventTouchID secondTouch = 62;
		const auto& firstCard = scene.resourceList->cards[0];
		const int firstCardX =
			firstCard->rect.x + std::max(1, firstCard->rect.w / 2);
		const int firstCardY =
			firstCard->rect.y + std::max(1, firstCard->rect.h / 2);
		ok = dispatch(
		{
			AEvent(ET_FINGERDOWN, firstTouch,
				firstCardX, firstCardY, false),
			AEvent(ET_FINGERDOWN, secondTouch,
				buttonX, buttonY, false),
			AEvent(ET_FINGERUP, secondTouch,
				buttonX, buttonY, false),
			AEvent(ET_FINGERCANCEL, firstTouch,
				firstCardX, firstCardY, false)
		}) && previewWasNotCommitted()
			&& !firstCard->ownsPointerInteraction(firstTouch)
			&& !card->ownsPointerInteraction(secondTouch) && ok;

		resetPreview();
		const EventTouchID bodyOwnerTouch = 63;
		const EventTouchID competingBodyTouch = 64;
		const int secondCardBodyX = card->rect.x + 8;
		const int secondCardBodyY =
			card->rect.y + std::max(1, card->rect.h / 2);
		ok = dispatch(
		{
			AEvent(ET_FINGERDOWN, bodyOwnerTouch,
				firstCardX, firstCardY, false),
			AEvent(ET_FINGERDOWN, competingBodyTouch,
				secondCardBodyX, secondCardBodyY, false),
			AEvent(ET_FINGERUP, competingBodyTouch,
				secondCardBodyX, secondCardBodyY, false),
			AEvent(ET_FINGERCANCEL, bodyOwnerTouch,
				firstCardX, firstCardY, false)
		}) && previewWasNotCommitted()
			&& !firstCard->ownsPointerInteraction(bodyOwnerTouch)
			&& !card->ownsPointerInteraction(competingBodyTouch)
			&& ok;

		resetPreview();
		const int firstVisibleIndexBeforeDrag =
			scene.resourceList->getFirstVisibleIndex();
		const EventTouchID scrollingTouch = 65;
		const int scrollingY =
			buttonY - ResourcePackList::ItemHeight - 20;
		ok = dispatch(
		{
			AEvent(ET_FINGERDOWN, scrollingTouch,
				buttonX, buttonY, false),
			AEvent(ET_FINGERMOTION, scrollingTouch,
				buttonX, scrollingY, false),
			AEvent(ET_FINGERUP, scrollingTouch,
				buttonX, scrollingY, false)
		}) && scene.logicRunning
			&& resourceManager.getActiveResourceRoot()
				== activeRootBefore
			&& scene.resourceList->getFirstVisibleIndex()
				> firstVisibleIndexBeforeDrag
			&& !scene.resourceList->listPointerDown
			&& !card->ownsPointerInteraction(scrollingTouch)
			&& ok;
		return ok;
	}

	static bool resourceCardSelectionGeometryIsContained(
		int width,
		int height,
		bool expectedSelectionBox)
	{
		ResourcePackCard card;
		card.rect = { 11, 13, width, height };
		card.setContent({ "Resource", "Author    Version", false });
		card.updateTextLayout(false, false);

		Rect selectionBoxRect;
		const bool hasSelectionBox =
			card.getSelectionBoxRect(selectionBoxRect);
		const bool titleIsHorizontallyContained =
			card.titleLabel->rect.x >= card.rect.x
			&& card.titleLabel->rect.w >= 1
			&& card.titleLabel->rect.x + card.titleLabel->rect.w
				<= card.rect.x + card.rect.w;
		const bool selectionBoxIsContained =
			!hasSelectionBox
			|| (selectionBoxRect.x >= card.rect.x
				&& selectionBoxRect.y >= card.rect.y
				&& selectionBoxRect.x + selectionBoxRect.w
					<= card.rect.x + card.rect.w
				&& selectionBoxRect.y + selectionBoxRect.h
					<= card.rect.y + card.rect.h);
		return hasSelectionBox == expectedSelectionBox
			&& titleIsHorizontallyContained
			&& selectionBoxIsContained;
	}

	static bool resourceCardUsesContainedTwoLineLayout(
		int width,
		int height,
		bool expectDescriptionButton,
		bool expectRecentSelectionBadge)
	{
		ResourcePackCard card;
		card.rect = { 11, 13, width, height };
		ResourcePackCardContent content;
		content.title = "Resource";
		content.authorAndVersion = u8"作者：Author    版本：1.0";
		content.showDescriptionAction = true;
		content.wasRecentlySelected = true;
		card.setContent(content);
		card.updateTextLayout(false, false);

		const bool titleIsContained = card.titleLabel->visible
			&& card.titleLabel->rect.x >= card.rect.x
			&& card.titleLabel->rect.y >= card.rect.y
			&& card.titleLabel->rect.x + card.titleLabel->rect.w
				<= card.rect.x + card.rect.w
			&& card.titleLabel->rect.y + card.titleLabel->rect.h
				<= card.rect.y + card.rect.h;
		const bool authorVersionIsContained =
			card.authorVersionLabel->visible
			&& card.authorVersionLabel->rect.x >= card.rect.x
			&& card.authorVersionLabel->rect.y >= card.rect.y
			&& card.authorVersionLabel->rect.x
				+ card.authorVersionLabel->rect.w
				<= card.rect.x + card.rect.w
			&& card.authorVersionLabel->rect.y
				+ card.authorVersionLabel->rect.h
				<= card.rect.y + card.rect.h
			&& card.titleLabel->rect.y + card.titleLabel->rect.h
				<= card.authorVersionLabel->rect.y;
		const bool usesEnlargedFonts =
			card.titleLabel->fontSize == 30
			&& card.authorVersionLabel->fontSize == 20;
		const bool descriptionButtonMatches =
			card.descriptionButton != nullptr
			&& card.descriptionButton->visible == expectDescriptionButton;
		Rect badgeRect;
		const bool hasBadge = card.getRecentSelectionBadgeRect(badgeRect);
		const bool badgeUsesReservedUpperRightLane = !hasBadge
			|| (badgeRect.x >= card.titleLabel->rect.x
					+ card.titleLabel->rect.w
				&& badgeRect.y >= card.rect.y
				&& badgeRect.x + badgeRect.w <= card.rect.x + card.rect.w
				&& badgeRect.y + badgeRect.h
					<= card.authorVersionLabel->rect.y);
		return titleIsContained
			&& authorVersionIsContained
			&& usesEnlargedFonts
			&& descriptionButtonMatches
			&& hasBadge == expectRecentSelectionBadge
			&& badgeUsesReservedUpperRightLane;
	}

	static bool resourceCardOnlineOnlyBadgesAreContained(
		int width,
		bool expectRecentSelectionBadge)
	{
		ResourcePackCard card;
		card.rect = { 11, 13, width, 94 };
		ResourcePackCardContent content;
		content.title = "Online Resource";
		content.authorAndVersion =
			u8"作者：Author    版本：1.0    未安装";
		content.wasRecentlySelected = true;
		content.onlineOnly = true;
		card.setContent(content);
		card.updateTextLayout(false, false);

		Rect onlineOnlyBadgeRect;
		Rect recentSelectionBadgeRect;
		const bool hasOnlineOnlyBadge =
			card.getOnlineOnlyBadgeRect(onlineOnlyBadgeRect);
		const bool hasRecentSelectionBadge =
			card.getRecentSelectionBadgeRect(recentSelectionBadgeRect);
		const bool onlineOnlyBadgeIsContained = hasOnlineOnlyBadge
			&& onlineOnlyBadgeRect.x >= card.titleLabel->rect.x
				+ card.titleLabel->rect.w
			&& onlineOnlyBadgeRect.y >= card.rect.y
			&& onlineOnlyBadgeRect.x + onlineOnlyBadgeRect.w
				<= card.rect.x + card.rect.w
			&& onlineOnlyBadgeRect.y + onlineOnlyBadgeRect.h
				<= card.authorVersionLabel->rect.y;
		const bool badgesDoNotOverlap = !hasRecentSelectionBadge
			|| onlineOnlyBadgeRect.x + onlineOnlyBadgeRect.w
				<= recentSelectionBadgeRect.x;
		const bool recentSelectionBadgeIsContained =
			!hasRecentSelectionBadge
			|| (recentSelectionBadgeRect.x >= card.rect.x
				&& recentSelectionBadgeRect.y >= card.rect.y
				&& recentSelectionBadgeRect.x
					+ recentSelectionBadgeRect.w
					<= card.rect.x + card.rect.w
				&& recentSelectionBadgeRect.y
					+ recentSelectionBadgeRect.h
					<= card.authorVersionLabel->rect.y);
		return onlineOnlyBadgeIsContained
			&& hasRecentSelectionBadge == expectRecentSelectionBadge
			&& badgesDoNotOverlap
			&& recentSelectionBadgeIsContained;
	}

	static int visibleResourceCount(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			? scene.resourceList->getVisibleItemCount() : 0;
	}

	static bool compactResourceListRetainsTypography(
		ResourceSelectScene& scene,
		int minimumVisibleCount)
	{
		if (!scene.compactMobileLayout || scene.resourceList == nullptr ||
			scene.resourceList->getVisibleItemCount() < minimumVisibleCount ||
			scene.resourceList->itemHeight != 88 ||
			scene.resourceList->itemGap != 6)
		{
			return false;
		}
		for (auto& card : scene.resourceList->cards)
		{
			if (card == nullptr || !card->visible || card->rect.w <= 0 ||
				card->rect.h <= 0)
			{
				continue;
			}
			card->updateTextLayout(false, false);
			if (card->titleLabel == nullptr ||
				card->authorVersionLabel == nullptr ||
				card->titleLabel->fontSize != 30 ||
				card->authorVersionLabel->fontSize != 20)
			{
				return false;
			}
		}
		return true;
	}

	static int firstVisibleResourceIndex(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			? scene.resourceList->getFirstVisibleIndex() : -1;
	}

	static Rect resourceListRect(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			? scene.resourceList->rect : Rect{ 0, 0, 0, 0 };
	}

	static Rect resourceScrollbarRect(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			? scene.resourceList->scrollbarRect : Rect{ 0, 0, 0, 0 };
	}

	static int expectedResourceScrollbarHeight(
		const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			? std::max(24,
				scene.resourceList->getVisibleItemCount() *
					scene.resourceList->itemHeight -
					scene.resourceList->itemGap)
			: 0;
	}

	static int presentedSelectedResourceIndex(const ResourceSelectScene& scene)
	{
		if (scene.resourceList == nullptr)
		{
			return -1;
		}
		int selectedIndex = -1;
		for (const auto& card : scene.resourceList->cards)
		{
			if (card == nullptr || !card->isSelected())
			{
				continue;
			}
			if (selectedIndex >= 0)
			{
				return -2;
			}
			selectedIndex = card->index;
		}
		return selectedIndex;
	}

	static int hoveredResourceIndex(const ResourceSelectScene& scene)
	{
		if (scene.resourceList == nullptr)
		{
			return -1;
		}
		for (const auto& card : scene.resourceList->cards)
		{
			if (card != nullptr && card->touchingID == TOUCH_MOUSEID)
			{
				return card->index;
			}
		}
		return -1;
	}

	static bool resourceListFocused(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr && scene.resourceList->isFocused();
	}

	static bool resourceSelectionIndicatorVisible(const ResourceSelectScene& scene)
	{
		return scene.resourceList != nullptr
			&& scene.resourceList->isSelectionIndicatorVisible();
	}

	static std::string focusedResourceControl(const ResourceSelectScene& scene)
	{
		return scene.focusManager.getFocusedNodeId();
	}

	static bool dispatchResourceKeyboard(ResourceSelectScene& scene, int key)
	{
		AEvent event(ET_KEYDOWN, key, 0, 0, false);
		return scene.onHandleEvent(event);
	}

	static bool dispatchResourceKeyboardFrame(
		ResourceSelectScene& scene, int key)
	{
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		engine->pushEvent(AEvent(ET_KEYDOWN, key, 0, 0, false));
		scene.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool dispatchResourceKeyboardFrameWithSyntheticMouseRefresh(
		ResourceSelectScene& scene,
		int key,
		bool pointerInsideFirstVisibleCard)
	{
		if (scene.resourceList == nullptr)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		AEvent keyDown(ET_KEYDOWN, key, 0, 0, false);
		engine->pushEvent(keyDown);
		const Rect& listRect = scene.resourceList->rect;
		Rect pointerTargetRect = listRect;
		const int firstVisibleIndex = scene.resourceList->getFirstVisibleIndex();
		if (pointerInsideFirstVisibleCard
			&& firstVisibleIndex >= 0
			&& firstVisibleIndex
				< static_cast<int>(scene.resourceList->cards.size())
			&& scene.resourceList->cards[firstVisibleIndex] != nullptr)
		{
			pointerTargetRect =
				scene.resourceList->cards[firstVisibleIndex]->rect;
		}
		const int pointerX = pointerInsideFirstVisibleCard
			? pointerTargetRect.x + std::max(1, pointerTargetRect.w / 2)
			: listRect.x - 1;
		const int pointerY = pointerInsideFirstVisibleCard
			? pointerTargetRect.y + std::max(1, pointerTargetRect.h / 2)
			: listRect.y - 1;
		AEvent syntheticMouseRefresh(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			pointerX,
			pointerY,
			false,
			true);
		engine->pushEvent(syntheticMouseRefresh);
		scene.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool dispatchRealResourcePointerFrame(
		ResourceSelectScene& scene, int cardIndex)
	{
		if (scene.resourceList == nullptr
			|| cardIndex < 0
			|| cardIndex >= static_cast<int>(scene.resourceList->cards.size())
			|| scene.resourceList->cards[cardIndex] == nullptr)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		const Rect& cardRect = scene.resourceList->cards[cardIndex]->rect;
		AEvent pointerMotion(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			cardRect.x + std::max(1, cardRect.w / 2),
			cardRect.y + std::max(1, cardRect.h / 2),
			false,
			false);
		engine->pushEvent(pointerMotion);
		scene.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static bool dispatchResourceListPointer(ResourceSelectScene& scene)
	{
		if (scene.resourceList == nullptr)
		{
			return false;
		}
		AEvent event(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			scene.resourceList->rect.x - 1,
			scene.resourceList->rect.y - 1,
			false);
		scene.resourceList->onHandleEvent(event);
		return true;
	}

	static bool dispatchResourceTouchSelection(
		ResourceSelectScene& scene, int cardIndex)
	{
		if (scene.resourceList == nullptr
			|| cardIndex < 0
			|| cardIndex >= static_cast<int>(
				scene.resourceList->cards.size())
			|| scene.resourceList->cards[cardIndex] == nullptr)
		{
			return false;
		}
		const Rect& cardRect =
			scene.resourceList->cards[cardIndex]->rect;
		const EventTouchID touchId = 27;
		AEvent touchDown(
			ET_FINGERDOWN,
			touchId,
			cardRect.x + std::max(1, cardRect.w / 2),
			cardRect.y + std::max(1, cardRect.h / 2),
			false);
		const bool handled =
			scene.resourceList->onHandleEvent(touchDown);
		scene.resourceList->onPointerInteractionCanceled(touchId);
		return handled;
	}

	static bool dispatchResourceScrollbarGesture(
		ResourceSelectScene& scene)
	{
		if (scene.resourceList == nullptr ||
			scene.resourceList->scrollbar == nullptr ||
			!scene.resourceList->scrollbar->visible)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}

		auto& list = *scene.resourceList;
		const Rect scrollbarRect = list.scrollbar->rect;
		const int pointerX =
			scrollbarRect.x + std::max(1, scrollbarRect.w / 2);
		const int hoverY = scrollbarRect.y + scrollbarRect.h - 2;
		const int selectedBeforeHover = list.selectedIndex;
		engine->pushEvent(AEvent(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			pointerX,
			hoverY,
			false));
		scene.allHandleEvents();
		const bool hoverWasExclusive =
			engine->getEventCount() == 0 &&
			list.selectedIndex == selectedBeforeHover &&
			!list.listPointerDown;

		const Rect thumbRect = list.scrollbar->getThumbRect();
		const int downY = thumbRect.y + std::max(1, thumbRect.h / 2);
		engine->pushEvent(AEvent(
			ET_MOUSEDOWN,
			MBC_MOUSE_LEFT,
			pointerX,
			downY,
			false));
		scene.allHandleEvents();
		const bool downWasExclusive =
			engine->getEventCount() == 0 &&
			list.scrollbarPointerId == TOUCH_MOUSEID &&
			!list.listPointerDown;

		engine->pushEvent(AEvent(
			ET_MOUSEMOTION,
			TOUCH_MOUSEID,
			pointerX,
			hoverY,
			false));
		scene.allHandleEvents();
		const bool dragWasExclusive =
			engine->getEventCount() == 0 &&
			list.scrollbarPointerId == TOUCH_MOUSEID &&
			!list.listPointerDown &&
			list.firstVisibleIndex == list.getMaximumFirstVisibleIndex() &&
			resourceDetailMatchesSelection(scene, list.selectedIndex);

		engine->pushEvent(AEvent(
			ET_MOUSEUP,
			MBC_MOUSE_LEFT,
			pointerX,
			hoverY,
			false));
		scene.allHandleEvents();
		const bool released =
			engine->getEventCount() == 0 &&
			list.scrollbarPointerId == TOUCH_UNTOUCHEDID &&
			!list.listPointerDown;
		return hoverWasExclusive && downWasExclusive &&
			dragWasExclusive && released;
	}

	static bool dispatchResourceConcurrentTouchOwnership(
		ResourceSelectScene& scene)
	{
		if (scene.resourceList == nullptr ||
			scene.resourceList->scrollbar == nullptr ||
			!scene.resourceList->scrollbar->visible ||
			scene.resourceList->cards.empty() ||
			scene.resourceList->cards.front() == nullptr)
		{
			return false;
		}
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		ResourceManager& manager = ResourceManager::instance();
		if (!manager.setActiveResourcePack(0))
		{
			return false;
		}
		const std::string activeRootBefore = manager.getActiveResourceRoot();
		auto dispatch =
			[engine, &scene](
				EventType type,
				EventTouchID pointerID,
				int x,
				int y)
			{
				engine->pushEvent(AEvent(
					type, pointerID, x, y, false));
				scene.allHandleEvents();
				return engine->getEventCount() == 0;
			};
		auto noCardOwns =
			[&scene](EventTouchID pointerID)
			{
				return std::none_of(
					scene.resourceList->cards.cbegin(),
					scene.resourceList->cards.cend(),
					[pointerID](
						const std::shared_ptr<ResourcePackCard>& card)
					{
						return card != nullptr &&
							card->ownsPointerInteraction(pointerID);
					});
			};

		auto& list = *scene.resourceList;
		const Rect scrollbarRect = list.scrollbar->rect;
		const Rect thumbRect = list.scrollbar->getThumbRect();
		const int scrollbarX =
			scrollbarRect.x + std::max(1, scrollbarRect.w / 2);
		const int scrollbarY =
			thumbRect.y + std::max(1, thumbRect.h / 2);
		const EventTouchID firstScrollbarTouch = 41;
		const EventTouchID secondScrollbarTouch = 42;
		bool ok = dispatch(
			ET_FINGERDOWN,
			firstScrollbarTouch,
			scrollbarX,
			scrollbarY);
		ok = dispatch(
			ET_FINGERDOWN,
			secondScrollbarTouch,
			scrollbarX,
			scrollbarY) &&
			list.scrollbarPointerId == firstScrollbarTouch &&
			!list.listPointerDown &&
			noCardOwns(secondScrollbarTouch) && ok;
		ok = dispatch(
			ET_FINGERUP,
			secondScrollbarTouch,
			scrollbarX,
			scrollbarY) &&
			list.scrollbarPointerId == firstScrollbarTouch &&
			manager.getActiveResourceRoot() == activeRootBefore && ok;
		ok = dispatch(
			ET_FINGERUP,
			firstScrollbarTouch,
			scrollbarX,
			scrollbarY) &&
			list.scrollbarPointerId == TOUCH_UNTOUCHEDID &&
			manager.getActiveResourceRoot() == activeRootBefore && ok;

		const Rect cardRect = list.cards.front()->rect;
		const int cardX = cardRect.x + 8;
		const int cardY =
			cardRect.y + std::max(1, cardRect.h / 2);
		const EventTouchID cardTouch = 43;
		const EventTouchID takeoverScrollbarTouch = 44;
		ok = dispatch(
			ET_FINGERDOWN, cardTouch, cardX, cardY) &&
			list.listPointerDown && ok;
		ok = dispatch(
			ET_FINGERDOWN,
			takeoverScrollbarTouch,
			scrollbarX,
			scrollbarY) &&
			list.scrollbarPointerId == takeoverScrollbarTouch &&
			!list.listPointerDown &&
			noCardOwns(cardTouch) && ok;
		ok = dispatch(
			ET_FINGERUP, cardTouch, cardX, cardY) &&
			manager.getActiveResourceRoot() == activeRootBefore && ok;
		ok = dispatch(
			ET_FINGERUP,
			takeoverScrollbarTouch,
			scrollbarX,
			scrollbarY) &&
			list.scrollbarPointerId == TOUCH_UNTOUCHEDID &&
			manager.getActiveResourceRoot() == activeRootBefore && ok;
		return ok;
	}

	static bool dispatchResourceResize(
		ResourceSelectScene& scene, int width, int height)
	{
		Engine* engine = Engine::getInstance();
		if (engine == nullptr || engine->getEventCount() != 0)
		{
			return false;
		}
		engine->setWindowSize(width, height);
		engine->pushEvent(AEvent(
			ET_WINDOWRESIZE, 0, width, height, false));
		scene.allHandleEvents();
		return engine->getEventCount() == 0;
	}

	static void synchronizeResourceFocusWithInput(ResourceSelectScene& scene)
	{
		scene.synchronizeSemanticFocusWithInput();
	}
};

namespace
{
struct ResourcePackExpectation
{
	const char* id;
	int gameType;
	int layoutGameType;
	int saveSlotCount;
	int optionMusicWidth;
	int optionSpeedMaximum;
	int dialogLineCount;
	Rect titleNewGameRect;
};

const ResourcePackExpectation ResourcePacks[] =
{
	{ "JXQY2", GAME_JXQY2, GAME_JXQY2, 7, 180, 100, 3, { 284, 227, 274, 36 } },
	{ "XJXQY", GAME_XJXQY, GAME_XJXQY, 9, 125, 2, 3, { 204, 164, 199, 51 } },
	{ "YYCS", GAME_YYCS, GAME_YYCS, 7, 194, 2, 3, { 327, 112, 81, 66 } }
};

bool check(bool condition, const std::string& message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

bool checkPack(
	bool condition,
	const ResourcePackExpectation& resourcePack,
	const std::string& expectation)
{
	std::cout << "ESSENTIAL_PATH pack=" << resourcePack.id
		<< " theme=" << (Config::useQingyuUi ? "qingyu" : "original")
		<< " result=" << (condition ? "pass" : "fail") << " path=" << expectation << '\n';
	return check(condition, std::string(resourcePack.id) + " " + expectation);
}

void configureGameManager(
	GameManager& gameManager,
	const ResourceManifest& manifest)
{
	gameManager.global.useWav = manifest.useWav;
	gameManager.global.applyResourceManifestFeatures(manifest);
	gameManager.global.loadUiSettings();
	gameManager.goodsManager.configureLayout();
	gameManager.magicManager.configureLayout();
	gameManager.global.data.canInput = true;
}

bool writeSaveMarker(int slot)
{
	const std::string content = "[State]\nReady=1\n";
	return File::writeFileChecked(
		"save/rpg" + std::to_string(slot) + "/game.ini",
		content.data(),
		static_cast<int>(content.size()));
}

std::vector<std::string> makeLongChoiceOptions(int count)
{
	std::vector<std::string> options;
	options.reserve(static_cast<std::size_t>(count));
	for (int index = 0; index < count; index++)
	{
		options.push_back(
			"Controller option " + std::to_string(index)
			+ " uses deliberately long text to exercise production pagination "
				"and stable footer navigation without opening a window.");
	}
	return options;
}

bool nearlyEqual(float left, float right, float tolerance = 0.00001f)
{
	return std::fabs(left - right) <= tolerance;
}

bool testControllerPromptContracts()
{
	bool ok = true;
	Engine* engine = Engine::getInstance();
	engine->setWindowSize(800, 600);
	const ControllerPromptDrawOptions regularOptions =
		ControllerPromptPresenter::bottomBarOptions(engine);
	ok = check(regularOptions.x == 8
		&& regularOptions.y == 540
		&& regularOptions.width == 784
		&& regularOptions.height == 52
		&& regularOptions.fontSize == 14
		&& regularOptions.itemGap == 12,
		"controller prompt bottom bar derives its regular viewport geometry")
		&& ok;

	engine->setWindowSize(640, 360);
	int compactWindowWidth = 0;
	int compactWindowHeight = 0;
	engine->getWindowSize(compactWindowWidth, compactWindowHeight);
	const ControllerPromptDrawOptions compactOptions =
		ControllerPromptPresenter::bottomBarOptions(engine);
	ok = check(compactWindowWidth == 640
		&& compactWindowHeight == 480
		&& compactOptions.x == 8
		&& compactOptions.y == 420
		&& compactOptions.width == 624
		&& compactOptions.height == 52
		&& compactOptions.fontSize == 12
		&& compactOptions.itemGap == 8,
		"controller prompt bottom bar derives its constrained compact viewport geometry")
		&& ok;

	const std::vector<std::string> worldPrompts =
		ControllerPromptPresenter::formatItems(
			ControllerPromptPresenter::worldPromptItems(),
			ControllerPromptLabelTheme{});
	ok = check(worldPrompts == std::vector<std::string>(
		{
			"[左摇杆] 移动",
			"[A] 交谈/互动",
			"[X] 攻击",
			"[RT] 武功一",
			"[RB+LT] 支援目标",
			"[Start] 系统",
			"[Back+Start] 长按切换触控"
		}),
		"world prompts expose the primary interaction, attack, skill, support target, and"
		" system actions through catalog-derived Xbox fallback labels") && ok;
	auto originalWorldPrompts = worldPrompts;
	originalWorldPrompts.erase(std::remove(originalWorldPrompts.begin(), originalWorldPrompts.end(),
		"[RB+LT] 支援目标"), originalWorldPrompts.end());
	ok = check(ControllerPromptPresenter::formatItems(ControllerPromptPresenter::worldPromptItems(false),
		ControllerPromptLabelTheme{}) == originalWorldPrompts,
		"the original game's controller prompt omits only the support target shortcut") && ok;
	engine->setWindowSize(800, 600);
	return ok;
}

bool testControllerHelpDismissalContract()
{
	bool ok = true;
	ControllerHelpOverlay overlay;
	overlay.setRunning(true);
	AEvent keyUp(ET_KEYUP, KEY_SPACE, 0, 0, false);
	ok = check(GamepadEssentialUITestAccess::dispatchControllerHelpEvent(
		overlay, keyUp)
		&& GamepadEssentialUITestAccess::controllerHelpIsRunning(overlay),
		"controller help occupies key-up without dismissing") && ok;

	AEvent keyDown(ET_KEYDOWN, KEY_SPACE, 0, 0, false);
	ok = check(GamepadEssentialUITestAccess::dispatchControllerHelpEvent(
		overlay, keyDown)
		&& !GamepadEssentialUITestAccess::controllerHelpIsRunning(overlay),
		"controller help dismisses on an arbitrary keyboard press") && ok;

	overlay.setRunning(true);
	ok = check(overlay.handleUIAction(UIAction::Details)
		&& !GamepadEssentialUITestAccess::controllerHelpIsRunning(overlay),
		"controller help dismisses on an arbitrary semantic gamepad action")
		&& ok;

	overlay.setRunning(true);
	AEvent fingerUp(ET_FINGERUP, 7, 320, 240, false);
	ok = check(GamepadEssentialUITestAccess::dispatchControllerHelpEvent(
		overlay, fingerUp)
		&& GamepadEssentialUITestAccess::controllerHelpIsRunning(overlay),
		"controller help occupies touch release without dismissing") && ok;

	AEvent fingerDown(ET_FINGERDOWN, 7, 320, 240, false);
	ok = check(GamepadEssentialUITestAccess::dispatchControllerHelpEvent(
		overlay, fingerDown)
		&& !GamepadEssentialUITestAccess::controllerHelpIsRunning(overlay),
		"controller help dismisses when the screen is touched") && ok;

	GamepadEssentialUITestAccess::resizeElementTree(overlay, 960, 540);
	ok = check(overlay.rect.x == 0 && overlay.rect.y == 0
		&& overlay.rect.w == 960 && overlay.rect.h == 540,
		"controller help remains a full-window modal after resize") && ok;
	return ok;
}

float expectedScrollbarVolume(const Scrollbar& scrollbar)
{
	if (scrollbar.max <= scrollbar.min)
	{
		return 0.0f;
	}
	return static_cast<float>(scrollbar.position - scrollbar.min)
		/ static_cast<float>(scrollbar.max - scrollbar.min);
}

int expectedDefaultSpeedPosition(const Scrollbar& scrollbar)
{
	if (scrollbar.max <= scrollbar.min)
	{
		return scrollbar.min;
	}
	return static_cast<int>(std::round(
		(SPEED_TIME_DEFAULT - SPEED_TIME_MIN)
			/ (SPEED_TIME_MAX - SPEED_TIME_MIN)
			* static_cast<float>(scrollbar.max - scrollbar.min)
			+ static_cast<float>(scrollbar.min)));
}

float expectedSpeedAtPosition(const Scrollbar& scrollbar)
{
	if (scrollbar.max <= scrollbar.min)
	{
		return SPEED_TIME_DEFAULT;
	}
	if (scrollbar.position <= scrollbar.min)
	{
		return SPEED_TIME_MIN;
	}
	if (scrollbar.position >= scrollbar.max)
	{
		return SPEED_TIME_MAX;
	}
	if (scrollbar.position == expectedDefaultSpeedPosition(scrollbar))
	{
		return SPEED_TIME_DEFAULT;
	}
	return static_cast<float>(scrollbar.position - scrollbar.min)
		/ static_cast<float>(scrollbar.max - scrollbar.min)
		* (SPEED_TIME_MAX - SPEED_TIME_MIN) + SPEED_TIME_MIN;
}

bool testResourceSelectionController(
	ResourceManager& resourceManager)
{
	bool ok = true;
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
	ok = check(ResourceManagerPolicyTestAccess::programUpdateCacheCleanupPreservesData(),
		"startup removes current and historical program caches while preserving live data and pending recovery") && ok;
#endif
	const std::string previousAssetsCollectionRoot =
		File::getAssetsCollectionRoot();
	const auto& packs = resourceManager.getDiscoveredPacks();
	const int playablePackCount = static_cast<int>(std::count_if(
		packs.begin(), packs.end(), [](const auto& pack)
		{
			return !pack.manifest.resourceOnly;
		}));
	if (!check(packs.size() >= 3,
		"resource selection discovers the production resource packs"))
	{
		return false;
	}
	ResourceSelectScene configurationErrorScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		configurationErrorScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::presentResourceConfigurationError(
			configurationErrorScene) &&
			GamepadEssentialUITestAccess::configurationErrorCannotEnter(
				configurationErrorScene),
		"resource configuration errors remain visible but cannot be entered")
		&& ok;
#if defined(__ANDROID__) || \
	defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	const bool originalExternalResourcesEnabled =
		Config::externalResourcesEnabled;
	Config::externalResourcesEnabled = true;
	ResourceSelectScene revokedPermissionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		revokedPermissionScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceExternalPresentationRequiresPermission(
				revokedPermissionScene),
		"persisted external-resource preference is never presented as enabled"
		" when Android all-files access is absent") && ok;
	Config::externalResourcesEnabled = false;
#endif

	ok = check(
		GamepadEssentialUITestAccess::
			resourceCardSelectionGeometryIsContained(280, 94, true)
			&& GamepadEssentialUITestAccess::
				resourceCardSelectionGeometryIsContained(82, 94, false)
			&& GamepadEssentialUITestAccess::
				resourceCardSelectionGeometryIsContained(83, 28, true)
			&& GamepadEssentialUITestAccess::
				resourceCardSelectionGeometryIsContained(83, 27, false)
			&& GamepadEssentialUITestAccess::
				resourceCardSelectionGeometryIsContained(1, 1, false),
		"resource card selection box and text lane stay inside normal and"
		" degenerate card rectangles") && ok;
	ok = check(
		GamepadEssentialUITestAccess::
			resourceCardUsesContainedTwoLineLayout(
				280, 94, true, true)
			&& GamepadEssentialUITestAccess::
				resourceCardUsesContainedTwoLineLayout(
					150, 94, false, false)
			&& GamepadEssentialUITestAccess::
				resourceCardUsesContainedTwoLineLayout(
					280, 76, true, true),
		"resource cards use enlarged title and author-version lines without"
		" crossing the card or mobile description-button lanes") && ok;
	ok = check(
		GamepadEssentialUITestAccess::
			resourceCardOnlineOnlyBadgesAreContained(280, true)
			&& GamepadEssentialUITestAccess::
				resourceCardOnlineOnlyBadgesAreContained(200, false),
		"online-only resource cards reserve a contained not-downloaded badge"
		" and prioritize it when the recent-selection badge does not fit")
		&& ok;
	ok = check(
		GamepadEssentialUITestAccess::localResourcesUsePreferredDisplayOrder()
			&& GamepadEssentialUITestAccess::
			mergedResourcesUsePreferredDisplayOrder(),
		"the last selection stays first and the player revision follows the trilogy"
		" ahead of installed and online mods")
		&& ok;

	ResourceSelectScene navigationScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		navigationScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceHeaderActionsAreLarge(navigationScene),
		"resource selection keeps all enlarged header actions contained")
		&& ok;
	ResourceSelectScene displaySettingsScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		displaySettingsScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::displaySettingsPageIsUsable(
			displaySettingsScene),
		"desktop resource selection opens a dedicated display-settings page"
		" and restores the resource list on return")
		&& ok;
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
	ok = check(GamepadEssentialUITestAccess::settingsCacheCleanupIsUsable(displaySettingsScene),
		"settings cache cleanup supports mouse, touch and semantic input while protecting active work, resources and saves") && ok;
#endif
#if !defined(__MOBILE__)
	ok = check(GamepadEssentialUITestAccess::displaySettingsUseSelectedDisplayModes(displaySettingsScene),
		"resolution choices use each display's supported modes, deduplicate"
		" presets, and preserve a custom window size") && ok;
#endif
	ResourceSelectScene removalScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		removalScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceRemovalRequiresExplicitSaveChoice(removalScene),
		"resource removal has no default save policy and enables deletion only"
		" after an explicit choice") && ok;
	ResourceSelectScene meteredDownloadScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		meteredDownloadScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			meteredDownloadRequiresSecondConfirmation(meteredDownloadScene),
		"metered downloads require a second confirmation and allow returning"
		" to the package summary") && ok;
	ResourceSelectScene compactActionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		compactActionScene, 400, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceHeaderActionsAreLarge(compactActionScene),
		"resource selection keeps enlarged actions inside the compact"
		" header") && ok;
	ok = check(
		GamepadEssentialUITestAccess::resourceExternalLinksStayVisible(
			navigationScene)
			&& GamepadEssentialUITestAccess::resourceExternalLinksStayVisible(
				compactActionScene),
		"resource selection keeps all four external links visible and aligned"
		" with the header action height") && ok;
#if defined(_WIN32) || defined(__linux__)
	ResourceSelectScene programUpdateScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		programUpdateScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::presentProgramUpdateAction(
			programUpdateScene) &&
		GamepadEssentialUITestAccess::programUpdateActionIsContained(
			programUpdateScene) &&
		programUpdateScene.handleUIAction(UIAction::NavigateUp) &&
		GamepadEssentialUITestAccess::focusedResourceControl(
			programUpdateScene) == "program-action" &&
		GamepadEssentialUITestAccess::activateProgramUpdate(
			programUpdateScene),
		"the unified check action stays available while a separate contained"
		" program action opens the update confirmation") && ok;
	ResourceSelectScene programPointerScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		programPointerScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::presentProgramUpdateAction(
			programPointerScene) &&
		GamepadEssentialUITestAccess::activateProgramUpdateWithPointer(
			programPointerScene) &&
		GamepadEssentialUITestAccess::
			startInvalidResourceInstallWithMouseAcrossLayout(
				programPointerScene),
		"the separate contained program action opens the update confirmation"
		" and its download button accepts a real pointer click across layout")
		&& ok;
	ResourceSelectScene modalProgramActionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		modalProgramActionScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			programActionStaysHiddenDuringModalRefresh(modalProgramActionScene),
		"program actions stay hidden when catalog-driven controls refresh behind"
		" a modal dialog and return after dismissal") && ok;
	ResourceSelectScene currentProgramScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		currentProgramScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::presentCurrentOnlineProgramDownload(
			currentProgramScene),
		"the program action downloads the sole online package at the current"
		" Version") && ok;
	ResourceSelectScene automaticProgramKeyboardScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		automaticProgramKeyboardScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::completeAutomaticProgramUpdateCheck(
			automaticProgramKeyboardScene, "9.9.0-test", true) &&
		GamepadEssentialUITestAccess::
			confirmAutomaticProgramUpdateAcrossKeyboardFrames(
				automaticProgramKeyboardScene),
		"a newer program version opens a separate confirmation while retaining"
		" the manual action, and keyboard selection and activation work in"
		" separate engine frames") && ok;
	ResourceSelectScene automaticProgramTouchScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		automaticProgramTouchScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::completeAutomaticProgramUpdateCheck(
			automaticProgramTouchScene, "9.9.0-test", true) &&
		GamepadEssentialUITestAccess::
			confirmAutomaticProgramUpdateWithTouchAcrossFrames(
				automaticProgramTouchScene),
		"the automatic program confirmation accepts touch down and touch up in"
		" separate engine frames with a layout pass between them") && ok;
	ResourceSelectScene currentAutomaticProgramScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		currentAutomaticProgramScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::completeAutomaticProgramUpdateCheck(
			currentAutomaticProgramScene,
			JxqyBuildVersion::EngineVersion,
			false),
		"an equal online program version keeps the manual reinstall action but"
		" does not open the automatic update confirmation") && ok;
#endif
#if defined(__ANDROID__) || \
	defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	ResourceSelectScene shortActionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		shortActionScene, 400, 360);
	ResourceSelectScene shortLandscapeScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		shortLandscapeScene, 800, 360);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceExternalFooterRowsDoNotOverlap(navigationScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalFooterRowsDoNotOverlap(compactActionScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalFooterRowsDoNotOverlap(shortActionScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalLayoutIsInsideViewport(
					navigationScene, 800, 480)
			&& GamepadEssentialUITestAccess::
				resourceExternalLayoutIsInsideViewport(
					compactActionScene, 400, 480)
			&& GamepadEssentialUITestAccess::
				resourceExternalLayoutIsInsideViewport(
					shortActionScene, 400, 360),
		"compact mobile resource selection keeps the external-resource action"
		" and all four external links contained in separate footer rows") && ok;
	ok = check(
		GamepadEssentialUITestAccess::resourceExternalLinksStayVisible(
			shortActionScene)
			&& GamepadEssentialUITestAccess::resourceExternalLinksStayVisible(
				shortLandscapeScene),
		"compact mobile resource selection keeps all four external links"
		" visible at short viewport sizes") && ok;
	ok = check(
		GamepadEssentialUITestAccess::
			resourceExternalGuidanceIsReadable(navigationScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalGuidanceIsReadable(compactActionScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalControlsDoNotOverlapContent(
					navigationScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalControlsDoNotOverlapContent(
					compactActionScene)
			&& GamepadEssentialUITestAccess::
				resourceExternalControlsDoNotOverlapContent(
					shortActionScene),
		"mobile external-resource action remains readable and does not overlap"
		" the resource list or detail panel") && ok;
	ok = check(
		GamepadEssentialUITestAccess::compactResourceListRetainsTypography(
			navigationScene, 2)
			&& GamepadEssentialUITestAccess::
				compactResourceListRetainsTypography(
					shortLandscapeScene, 1),
		"compact 800x480 and 800x360 mobile layouts keep resource"
		" cards while retaining the 30px title and 20px author-version fonts")
		&& ok;
	ok = check(
		GamepadEssentialUITestAccess::
			resourceExternalPresentationIsDisabled(navigationScene)
			&& GamepadEssentialUITestAccess::
				externalResourceDirectoryHint(navigationScene) ==
					"/storage/emulated/0/Download/jxqy/assets/",
		"mobile external resources start disabled and present the fixed device"
		" directory even when the host surrogate has no Android storage root")
		&& ok;
	ResourceSelectScene externalPermissionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(externalPermissionScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceExternalDetailsRequireConfirmation(externalPermissionScene),
		"the mobile external-resource button opens a modal explanation and"
		" closing it does not change the setting without confirmation") && ok;
	ok = check(
		GamepadEssentialUITestAccess::
			beginExternalPermissionRequest(externalPermissionScene)
			&& !Config::externalResourcesEnabled
			&& GamepadEssentialUITestAccess::
				resourceExternalPresentationIsWaiting(externalPermissionScene),
		"requesting external-resource permission does not present or persist"
		" the feature as enabled before permission is granted") && ok;
#endif
	const ResourcePackCardContent firstCard =
		GamepadEssentialUITestAccess::resourceCardContent(
			navigationScene, 0);
	const std::string expectedFirstVersion =
		packs[0].manifest.releaseMetadata.displayVersion.empty()
			? std::string(u8"未声明")
			: packs[0].manifest.releaseMetadata.displayVersion;
	const std::string expectedFirstAuthor =
		packs[0].getDisplayAuthorText().empty()
			? std::string(u8"作者：未声明")
			: packs[0].getDisplayAuthorText();
	const std::string expectedFirstTitle = packs[0].manifest.name.empty()
		? std::string(u8"未命名资源") : packs[0].manifest.name;
#ifdef __MOBILE__
	const bool expectedDescriptionAction = true;
#else
	const bool expectedDescriptionAction = false;
#endif
	ok = check(firstCard.title == expectedFirstTitle
			&& firstCard.authorAndVersion
				== expectedFirstAuthor + u8"    版本："
					+ expectedFirstVersion
			&& firstCard.showDescriptionAction
				== expectedDescriptionAction
			&& firstCard.wasRecentlySelected
				== packs[0].wasRecentlySelected
			&& !firstCard.onlineOnly,
		"resource cards expose only title and author-version text plus the"
		" mobile-only description action and applicable status markers") && ok;
	ok = check(
		GamepadEssentialUITestAccess::selectedResourceDetailIndex(
			navigationScene) == 0
			&& GamepadEssentialUITestAccess::
				selectedResourceDetailsContainSecondaryMetadata(
					navigationScene, packs[0])
			&& !GamepadEssentialUITestAccess::selectedResourceDescription(
				navigationScene).empty()
			&& (packs[0].manifest.releaseMetadata.
					descriptionFilePath.empty()
				|| GamepadEssentialUITestAccess::
					selectedResourceDescriptionLoadedFromPack(
						navigationScene))
			&& (!packs[0].manifest.releaseMetadata.coverPath.empty()
				|| GamepadEssentialUITestAccess::
					selectedResourceUsesCoverPlaceholder(navigationScene)),
		"resource selection moves ID, release, compatibility, and recent-use"
		" metadata into matching details, reads a declared description, and"
		" uses one cover placeholder when no cover is declared") && ok;
#ifdef __MOBILE__
	ResourceSelectScene descriptionActionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		descriptionActionScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			resourceDescriptionActionGeometryIsContained(
				descriptionActionScene, 1, true)
			&& GamepadEssentialUITestAccess::
				dispatchResourceDescriptionAction(
					descriptionActionScene, 1, true)
			&& GamepadEssentialUITestAccess::
				dispatchResourceDescriptionAction(
					descriptionActionScene, 1, false)
			&& GamepadEssentialUITestAccess::
				dispatchCanceledResourceDescriptionGestures(
					descriptionActionScene, 1),
		"mobile description action keeps a 72x29 in-card hit target, selects the inline"
		" description on a completed tap, and ignores release-outside, cancel, and"
		" drag or a second pointer without activating a MOD") && ok;
#else
	ok = check(
		GamepadEssentialUITestAccess::
			resourceDescriptionActionGeometryIsContained(
				navigationScene, 0, false),
		"desktop resource cards do not add the mobile description action") && ok;
#endif
	ResourceSelectScene scrollbarScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		scrollbarScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceScrollbarGesture(
			scrollbarScene),
		"resource scrollbar hover and drag own one exclusive pointer"
		" transaction while keeping selection details coherent") && ok;
	ResourceSelectScene concurrentTouchScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		concurrentTouchScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::
			dispatchResourceConcurrentTouchOwnership(
				concurrentTouchScene),
		"resource scrollbar ownership rejects a second touch and cancels"
		" an earlier card press without confirming a pack") && ok;
	ok = check(!GamepadEssentialUITestAccess::resourceListFocused(navigationScene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(
			navigationScene)
		&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(
			navigationScene) == 0
		&& GamepadEssentialUITestAccess::focusedResourceControl(navigationScene)
			== "resource-list"
		&& GamepadEssentialUITestAccess::selectedResourceIndex(navigationScene) == 0,
		"resource selection presents its default candidate without claiming"
		" keyboard or gamepad focus") && ok;
	ok = check(GamepadEssentialUITestAccess::dispatchResourceKeyboard(
		navigationScene, KEY_DOWN)
		&& GamepadEssentialUITestAccess::resourceListFocused(navigationScene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(
			navigationScene)
		&& GamepadEssentialUITestAccess::selectedResourceIndex(navigationScene) == 1
		&& GamepadEssentialUITestAccess::resourceDetailMatchesSelection(
			navigationScene, 1),
		"resource selection restores keyboard focus, performs the first item"
		" step, and refreshes details") && ok;

	Engine* engine = Engine::getInstance();
	int previousWindowWidth = 0;
	int previousWindowHeight = 0;
	engine->getWindowSize(previousWindowWidth, previousWindowHeight);
	engine->setWindowSize(1280, 720);
	for (const bool pointerInsideFirstVisibleCard : { false, true })
	{
		ResourceSelectScene frameScene;
		ok = check(
			GamepadEssentialUITestAccess::prepareProductionResourceSelection(
				frameScene) &&
			GamepadEssentialUITestAccess::automaticCatalogCheckStarted(
				frameScene),
			"resource selection production initialization starts one automatic"
			" catalog check and creates the keyboard synthetic-refresh fixture")
			&& ok;
		ok = check(
			GamepadEssentialUITestAccess::
				dispatchResourceKeyboardFrameWithSyntheticMouseRefresh(
					frameScene,
					KEY_DOWN,
					pointerInsideFirstVisibleCard)
				&& GamepadEssentialUITestAccess::selectedResourceIndex(
					frameScene) == 1
				&& GamepadEssentialUITestAccess::firstVisibleResourceIndex(
					frameScene) == 0
				&& GamepadEssentialUITestAccess::resourceListFocused(frameScene)
				&& GamepadEssentialUITestAccess::
					resourceSelectionIndicatorVisible(frameScene)
				&& GamepadEssentialUITestAccess::
					presentedSelectedResourceIndex(frameScene) == 1
				&& GamepadEssentialUITestAccess::
					resourceHeaderActionsAreLarge(frameScene),
			std::string(
				"resource selection keeps a single keyboard step and its"
				" concrete selected card across the engine synthetic mouse"
				" refresh when the pointer is ")
				+ (pointerInsideFirstVisibleCard
					? "inside the list"
					: "outside the list")) && ok;
	}

	ResourceSelectScene realPointerScene;
	const std::string activeRootBeforePointer =
		resourceManager.getActiveResourceRoot();
	ok = check(
		GamepadEssentialUITestAccess::prepareProductionResourceSelection(
			realPointerScene)
			&& GamepadEssentialUITestAccess::dispatchRealResourcePointerFrame(
				realPointerScene, 1)
			&& GamepadEssentialUITestAccess::selectedResourceIndex(
				realPointerScene) == 1
			&& GamepadEssentialUITestAccess::resourceDetailMatchesSelection(
				realPointerScene, 1)
			&& GamepadEssentialUITestAccess::hoveredResourceIndex(
				realPointerScene) == 1
			&& !GamepadEssentialUITestAccess::resourceListFocused(
				realPointerScene)
			&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(
				realPointerScene)
			&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(
				realPointerScene) == 1
			&& resourceManager.getActiveResourceRoot()
				== activeRootBeforePointer,
		"resource selection keeps real mouse takeover, refreshes card details,"
		" presents the current candidate, and does not activate it")
		&& ok;

	ResourceSelectScene touchScene;
	const std::string activeRootBeforeTouch =
		resourceManager.getActiveResourceRoot();
	ok = check(
		GamepadEssentialUITestAccess::prepareProductionResourceSelection(
			touchScene)
			&& GamepadEssentialUITestAccess::dispatchResourceTouchSelection(
				touchScene, 1)
			&& GamepadEssentialUITestAccess::selectedResourceIndex(
				touchScene) == 1
			&& GamepadEssentialUITestAccess::resourceDetailMatchesSelection(
				touchScene, 1)
			&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(
				touchScene)
			&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(
				touchScene) == 1
			&& resourceManager.getActiveResourceRoot()
				== activeRootBeforeTouch,
		"resource selection presents the touch candidate and refreshes its"
		" details without activating it") && ok;

	engine->setWindowSize(previousWindowWidth, previousWindowHeight);

	ResourceSelectScene resizeScene;
	engine->setWindowSize(800, 720);
	GamepadEssentialUITestAccess::prepareResourceSelection(
		resizeScene, 800, 720);
	const int tallVisibleCount =
		GamepadEssentialUITestAccess::visibleResourceCount(resizeScene);
	const int resizeTargetIndex = std::min(
		playablePackCount - 1,
		std::max(1, tallVisibleCount - 1));
	for (int index = 0; index < resizeTargetIndex; index++)
	{
		resizeScene.handleUIAction(UIAction::NavigateDown);
	}
	const Rect tallListRect =
		GamepadEssentialUITestAccess::resourceListRect(resizeScene);
	const Rect tallDetailRect =
		GamepadEssentialUITestAccess::resourceDetailRect(resizeScene);
	const Rect tallCoverRect =
		GamepadEssentialUITestAccess::resourceCoverRect(resizeScene);
	ok = check(tallVisibleCount > 1
			&& GamepadEssentialUITestAccess::resourceDetailsUseWideLayout(
				resizeScene)
			&& tallDetailRect.x >= tallListRect.x + tallListRect.w
			&& tallCoverRect.x >= tallDetailRect.x
			&& tallCoverRect.y >= tallDetailRect.y
			&& tallCoverRect.x + tallCoverRect.w
				<= tallDetailRect.x + tallDetailRect.w
			&& tallCoverRect.y + tallCoverRect.h
				<= tallDetailRect.y + tallDetailRect.h
			&& GamepadEssentialUITestAccess::selectedResourceIndex(
				resizeScene) == resizeTargetIndex
			&& GamepadEssentialUITestAccess::focusedResourceControl(
				resizeScene) == "resource-list",
		"resource selection resize fixture reaches a non-default visible card")
		&& ok;
	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceResize(
			resizeScene, 719, 720)
			&& GamepadEssentialUITestAccess::resourceDetailsUseWideLayout(
				resizeScene),
		"resource selection keeps the wide layout immediately below the"
		" responsive margin transition") && ok;
	const Rect beforeMarginTransitionListRect =
		GamepadEssentialUITestAccess::resourceListRect(resizeScene);
	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceResize(
			resizeScene, 720, 720)
			&& GamepadEssentialUITestAccess::resourceDetailsUseWideLayout(
				resizeScene)
			&& GamepadEssentialUITestAccess::resourceListRect(resizeScene).w
				>= beforeMarginTransitionListRect.w,
		"resource selection width increase does not regress to a narrower"
		" layout at the margin transition") && ok;
	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceResize(
			resizeScene, 640, 480),
		"resource selection consumes a production resize event") && ok;
	const Rect compactListRect =
		GamepadEssentialUITestAccess::resourceListRect(resizeScene);
	const Rect compactDetailRect =
		GamepadEssentialUITestAccess::resourceDetailRect(resizeScene);
	const Rect compactScrollbarRect =
		GamepadEssentialUITestAccess::resourceScrollbarRect(resizeScene);
	const int compactVisibleCount =
		GamepadEssentialUITestAccess::visibleResourceCount(resizeScene);
	const int compactFirstVisibleIndex =
		GamepadEssentialUITestAccess::firstVisibleResourceIndex(resizeScene);
	ok = check(compactListRect.x != tallListRect.x
			|| compactListRect.y != tallListRect.y
			|| compactListRect.w != tallListRect.w
			|| compactListRect.h != tallListRect.h,
		"resource selection resize event does not leave the old list geometry")
		&& ok;
	ok = check(compactVisibleCount > 0
			&& compactVisibleCount <= tallVisibleCount
			&& compactListRect.h < tallListRect.h
			&& !GamepadEssentialUITestAccess::resourceDetailsUseWideLayout(
				resizeScene)
			&& compactDetailRect.y + compactDetailRect.h
				<= compactListRect.y
			&& compactScrollbarRect.y == compactListRect.y
			&& compactScrollbarRect.y + compactScrollbarRect.h
				<= compactListRect.y + compactListRect.h
			&& compactScrollbarRect.h ==
				GamepadEssentialUITestAccess::
					expectedResourceScrollbarHeight(resizeScene)
			&& GamepadEssentialUITestAccess::selectedResourceIndex(
				resizeScene) == resizeTargetIndex
			&& compactFirstVisibleIndex <= resizeTargetIndex
			&& resizeTargetIndex
				< compactFirstVisibleIndex + compactVisibleCount
			&& GamepadEssentialUITestAccess::focusedResourceControl(
				resizeScene) == "resource-list"
			&& GamepadEssentialUITestAccess::
				resourceHeaderActionsAreLarge(resizeScene),
		"resource selection resize preserves its selected card and keeps it"
		" inside the compact visible range") && ok;

	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceResize(
			resizeScene, 1100, 500),
		"resource selection consumes the 1100x500 landscape resize") && ok;
	const Rect landscapeListRect =
		GamepadEssentialUITestAccess::resourceListRect(resizeScene);
	const Rect landscapeDetailRect =
		GamepadEssentialUITestAccess::resourceDetailRect(resizeScene);
	const Rect landscapeCoverRect =
		GamepadEssentialUITestAccess::resourceCoverRect(resizeScene);
	ok = check(
		GamepadEssentialUITestAccess::resourceDetailsUseWideLayout(
			resizeScene)
			&& landscapeListRect.w > 0
			&& landscapeListRect.h > 0
			&& landscapeDetailRect.w > 0
			&& landscapeDetailRect.h > 0
			&& landscapeDetailRect.x
				>= landscapeListRect.x + landscapeListRect.w
			&& landscapeCoverRect.x >= landscapeDetailRect.x
			&& landscapeCoverRect.y >= landscapeDetailRect.y
			&& landscapeCoverRect.x + landscapeCoverRect.w
				<= landscapeDetailRect.x + landscapeDetailRect.w
			&& landscapeCoverRect.y + landscapeCoverRect.h
				<= landscapeDetailRect.y + landscapeDetailRect.h,
		"resource selection keeps list, details, and cover contained in the"
		" 1100x500 landscape layout") && ok;

	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceResize(
			resizeScene, 400, 480),
		"resource selection consumes the narrow-screen resize") && ok;
	const Rect narrowListRect =
		GamepadEssentialUITestAccess::resourceListRect(resizeScene);
	const Rect narrowDetailRect =
		GamepadEssentialUITestAccess::resourceDetailRect(resizeScene);
	const Rect narrowCoverRect =
		GamepadEssentialUITestAccess::resourceCoverRect(resizeScene);
	ok = check(
		!GamepadEssentialUITestAccess::resourceDetailsUseWideLayout(
			resizeScene)
			&& narrowListRect.w > 0
			&& narrowListRect.h > 0
			&& narrowDetailRect.w > 0
			&& narrowDetailRect.h > 0
			&& narrowDetailRect.y + narrowDetailRect.h
				<= narrowListRect.y
			&& narrowCoverRect.x >= narrowDetailRect.x
			&& narrowCoverRect.y >= narrowDetailRect.y
			&& narrowCoverRect.x + narrowCoverRect.w
				<= narrowDetailRect.x + narrowDetailRect.w
			&& narrowCoverRect.y + narrowCoverRect.h
				<= narrowDetailRect.y + narrowDetailRect.h
			&& GamepadEssentialUITestAccess::
				resourceDescriptionActionGeometryIsContained(
					resizeScene, resizeTargetIndex,
					expectedDescriptionAction),
		"resource selection keeps positive contained detail geometry and the"
		" optional description action on a narrow screen") && ok;

	ok = check(
			GamepadEssentialUITestAccess::navigateResourceSelectionToUpdate(
				resizeScene)
			&& resizeScene.handleUIAction(UIAction::NavigateRight)
			&& GamepadEssentialUITestAccess::focusedResourceControl(
				resizeScene) == "exit",
		"resource selection resize fixture reaches update and exit actions")
		&& ok;
	const int firstVisibleBeforeExpandedResize =
		GamepadEssentialUITestAccess::firstVisibleResourceIndex(resizeScene);
	ok = check(
		GamepadEssentialUITestAccess::dispatchResourceResize(
			resizeScene, 1024, 720)
			&& GamepadEssentialUITestAccess::focusedResourceControl(
				resizeScene) == "exit"
			&& GamepadEssentialUITestAccess::selectedResourceIndex(
				resizeScene) == resizeTargetIndex
			&& GamepadEssentialUITestAccess::firstVisibleResourceIndex(
				resizeScene) == firstVisibleBeforeExpandedResize
			&& GamepadEssentialUITestAccess::
				resourceHeaderActionsAreLarge(resizeScene),
		"resource selection expanded resize preserves exit focus, selected"
		" card, and the existing valid list range") && ok;
	engine->setWindowSize(previousWindowWidth, previousWindowHeight);

	ok = check(GamepadEssentialUITestAccess::dispatchResourceListPointer(navigationScene)
		&& !GamepadEssentialUITestAccess::resourceListFocused(navigationScene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(
			navigationScene)
		&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(
			navigationScene) == 1,
		"resource list pointer takeover hides semantic focus but preserves the"
		" current selection frame") && ok;
	ok = check(navigationScene.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::resourceListFocused(navigationScene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(
			navigationScene)
		&& GamepadEssentialUITestAccess::selectedResourceIndex(navigationScene) == 2,
		"resource selection restores focus and performs the first semantic item step") && ok;

	ResourceSelectScene controlsScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(controlsScene, 800, 480);
	bool headerTraversalSucceeded =
		controlsScene.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "check-updates"
		&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(
			controlsScene)
			== GamepadEssentialUITestAccess::selectedResourceIndex(
				controlsScene)
		&& controlsScene.handleUIAction(UIAction::NavigateLeft)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "display-settings"
		&& controlsScene.handleUIAction(UIAction::NavigateLeft)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "save-management"
		&& controlsScene.handleUIAction(UIAction::NavigateLeft)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "cheat-help";
	headerTraversalSucceeded = headerTraversalSucceeded
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "save-management"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "display-settings"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "check-updates"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "exit"
		&& controlsScene.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "resource-list";
	ok = check(headerTraversalSucceeded,
		"resource selection traverses its list and available header actions without"
		" hiding the selected card") && ok;
	ok = check(controlsScene.handleUIAction(UIAction::NavigateLeft)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "cheat-help"
		&& controlsScene.handleUIAction(UIAction::Confirm)
		&& GamepadEssentialUITestAccess::resourceCheatHelpIsModal(controlsScene)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "cheat-help-close"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "cheat-help-close"
		&& controlsScene.handleUIAction(UIAction::Cancel)
		&& !GamepadEssentialUITestAccess::resourceCheatHelpVisible(controlsScene)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "cheat-help"
		&& controlsScene.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "resource-list",
		"resource selection cheat help blocks the underlying controls and"
		" restores header focus after dismissal") && ok;
	ResourceSelectScene cheatHelpPointerScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		cheatHelpPointerScene, 400, 480);
	ok = check(
		GamepadEssentialUITestAccess::openResourceCheatHelpWithPointer(
			cheatHelpPointerScene)
			&& GamepadEssentialUITestAccess::resourceCheatHelpIsModal(
				cheatHelpPointerScene)
			&& GamepadEssentialUITestAccess::closeResourceCheatHelpWithPointer(
				cheatHelpPointerScene)
			&& !GamepadEssentialUITestAccess::resourceCheatHelpVisible(
				cheatHelpPointerScene),
		"resource selection opens and closes cheat help through real pointer"
		" click frames") && ok;
	for (int index = 1; index < playablePackCount; index++)
	{
		controlsScene.handleUIAction(UIAction::NavigateDown);
	}
#if defined(__ANDROID__) || \
	defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	ok = check(GamepadEssentialUITestAccess::selectedResourceIndex(controlsScene)
			== playablePackCount - 1
		&& controlsScene.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "enable-external"
		&& controlsScene.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "external-link-0"
		&& controlsScene.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "enable-external"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "check-updates"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "exit",
		"mobile resource selection reaches the external-resource toggle and"
		" external links before returning to exit") && ok;
#else
	ok = check(GamepadEssentialUITestAccess::selectedResourceIndex(controlsScene)
			== playablePackCount - 1
		&& controlsScene.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "external-link-0"
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "external-link-1"
		&& controlsScene.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "resource-list"
		&& GamepadEssentialUITestAccess::navigateResourceSelectionToUpdate(
			controlsScene)
		&& controlsScene.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedResourceControl(controlsScene)
			== "exit",
		"resource selection navigates from the last card to the external"
		" links row and back through update to the exit action") && ok;
#endif
	controlsScene.setRunning(true);
	ok = check(controlsScene.handleUIAction(UIAction::Confirm)
		&& (controlsScene.result & erExit) != 0,
		"resource selection confirms its focused exit action") && ok;

	ResourceSelectScene pageScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(pageScene, 800, 480);
	const int visibleCount =
		GamepadEssentialUITestAccess::visibleResourceCount(pageScene);
	ok = check(visibleCount > 0
		&& pageScene.handleUIAction(UIAction::PanelNext)
		&& GamepadEssentialUITestAccess::selectedResourceIndex(pageScene)
			== visibleCount % playablePackCount,
		"resource selection maps panel-next to a visible-page step") && ok;

	ResourceSelectScene cancelScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(cancelScene, 800, 480);
	cancelScene.setRunning(true);
	ok = check(cancelScene.handleUIAction(UIAction::Cancel)
		&& (cancelScene.result & erExit) != 0,
		"resource selection consumes cancel and returns exit") && ok;

	ResourceSelectScene onlineCatalogScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		onlineCatalogScene, 800, 480);
	ResourceSelectScene sameVersionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		sameVersionScene, 800, 480);
	const int sameVersionLocalPackIndex =
		GamepadEssentialUITestAccess::resourceEntryLocalPackIndex(
			sameVersionScene, 0);
	OnlineUpdate::Catalog sameVersionCatalog;
	OnlineUpdate::ResourcePackage sameVersionPackage;
	sameVersionPackage.gameId =
		packs[sameVersionLocalPackIndex].manifest.id;
	sameVersionPackage.displayName = "Same Version";
	sameVersionPackage.versionText =
		packs[sameVersionLocalPackIndex].manifest.releaseMetadata.displayVersion;
	sameVersionPackage.artifactPath = "resources/same-version.zip";
	sameVersionPackage.artifactSize = 1024;
	sameVersionPackage.crc32Hex = "11111111";
	OnlineUpdate::IncrementalResourcePackage sameVersionIncremental;
	sameVersionIncremental.artifactPath =
		"resources/same-version-incremental.zip";
	sameVersionIncremental.artifactSize = 256;
	sameVersionIncremental.crc32Hex = "22222222";
	sameVersionPackage.incrementalPackage = sameVersionIncremental;
	OnlineUpdate::IncrementalResourcePackage sameVersionFirstIncremental;
	sameVersionFirstIncremental.artifactPath =
		"resources/same-version-incremental-001.zip";
	sameVersionFirstIncremental.artifactSize = 128;
	sameVersionFirstIncremental.crc32Hex = "12121212";
	sameVersionPackage.incrementalChain = {
		sameVersionFirstIncremental, sameVersionIncremental };
	sameVersionCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(sameVersionPackage.gameId),
		sameVersionPackage);
	auto& mutablePacks = const_cast<std::vector<ResourceManager::ResourcePack>&>(
		resourceManager.getDiscoveredPacks());
	const std::string previousFullReceipt =
		mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
			installedArtifactCrc32;
	const std::string previousIncrementalReceipt =
		mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
			installedIncrementalArtifactCrc32;
	const std::string previousIncrementalChainReceipt =
		mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
			installedIncrementalChainCrc32s;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedArtifactCrc32 = sameVersionPackage.crc32Hex;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalArtifactCrc32 = sameVersionIncremental.crc32Hex;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s =
			sameVersionFirstIncremental.crc32Hex + "," +
			sameVersionIncremental.crc32Hex;
	ok = check(
		sameVersionLocalPackIndex >= 0 &&
		!sameVersionPackage.versionText.empty() &&
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			sameVersionScene, sameVersionCatalog) &&
		GamepadEssentialUITestAccess::selectResourceEntry(
			sameVersionScene,
			GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
				sameVersionScene, sameVersionPackage.gameId)) &&
		GamepadEssentialUITestAccess::selectedResourceMatchesOnlineVersion(
			sameVersionScene) &&
		GamepadEssentialUITestAccess::resourceOnlineActionIsAvailable(
			sameVersionScene),
		"matching local and online versions are labelled as current while"
		" keeping the explicit re-download action") && ok;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s =
			sameVersionFirstIncremental.crc32Hex;
	ok = check(
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			sameVersionScene, sameVersionCatalog) &&
		GamepadEssentialUITestAccess::selectResourceEntry(
			sameVersionScene,
			GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
				sameVersionScene, sameVersionPackage.gameId)) &&
		GamepadEssentialUITestAccess::selectedResourceNeedsContinueUpdate(
			sameVersionScene),
		"an incomplete chain receipt is labelled as resource content that still"
		" needs the continue-update action") && ok;
	ok = check(GamepadEssentialUITestAccess::confirmInstalledUpdateScope(sameVersionScene, sameVersionPackage.gameId),
		"check updates offers only the missing patch and returns focus after cancelling without downloading") && ok;
	sameVersionScene.setRunning(true);
	GamepadEssentialUITestAccess::confirmSelectedResource(sameVersionScene);
	ok = check(
		GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			sameVersionScene) &&
		GamepadEssentialUITestAccess::
			resourceInstallConfirmationUsesIncrementalOnly(sameVersionScene) &&
		GamepadEssentialUITestAccess::
			cancelLocalEntryUpdatePromptWithKeyboard(sameVersionScene),
		"entering an installed resource detects an incomplete incremental chain"
		" even when its display version is unchanged, and Back dismisses the"
		" prompt without entering") && ok;
	for (const Point size : { Point{1280, 720}, Point{800, 480}, Point{640, 480}, Point{400, 360} })
	{
		for (const bool useTouch : { false, true })
		{
			sameVersionScene.setRunning(true);
			GamepadEssentialUITestAccess::confirmSelectedResource(sameVersionScene);
			ok = check(GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(sameVersionScene) &&
				GamepadEssentialUITestAccess::cancelLocalEntryUpdatePromptWithPointerAcrossFrames(
					sameVersionScene, useTouch, size.x, size.y),
				"the visible entry-update Back button closes the prompt without entering or downloading"
				" across pointer down, layout and release frames") && ok;
			GamepadEssentialUITestAccess::cancelResourceInstallConfirmation(sameVersionScene);
		}
	}
	GamepadEssentialUITestAccess::confirmSelectedResource(sameVersionScene);
	ok = check(GamepadEssentialUITestAccess::cancelLocalEntryUpdatePromptThroughFocusedBack(sameVersionScene),
		"keyboard focus reaches the visible entry-update Back action and returns to the game list") && ok;
	GamepadEssentialUITestAccess::cancelResourceInstallConfirmation(sameVersionScene);
	GamepadEssentialUITestAccess::confirmSelectedResource(sameVersionScene);
	ok = check(
		GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			sameVersionScene) &&
		GamepadEssentialUITestAccess::
			activateLocalEntryUpdateWithKeyboardAcrossFrames(sameVersionScene),
		"the entry update prompt activates its update action only after keyboard"
		" focus movement and confirmation occur in separate engine frames") && ok;
	sameVersionScene.handleUIAction(UIAction::Cancel);
	GamepadEssentialUITestAccess::confirmSelectedResource(sameVersionScene);
	ok = check(
		GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			sameVersionScene) &&
		GamepadEssentialUITestAccess::
			enterWithoutLocalUpdateWithTouchAcrossFrames(sameVersionScene),
		"the entry update prompt allows explicitly entering the installed copy"
		" through touch down and up frames separated by a layout pass") && ok;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalArtifactCrc32 =
			sameVersionIncremental.crc32Hex;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s =
			sameVersionFirstIncremental.crc32Hex + "," +
			sameVersionIncremental.crc32Hex;
	sameVersionScene.setRunning(true);
	GamepadEssentialUITestAccess::confirmSelectedResource(sameVersionScene);
	ok = check(
		!GamepadEssentialUITestAccess::resourceSceneRunning(sameVersionScene) &&
		!GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			sameVersionScene),
		"entering a resource whose full and incremental receipts already match"
		" does not show a redundant update prompt") && ok;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedArtifactCrc32 = previousFullReceipt;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalArtifactCrc32 = previousIncrementalReceipt;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s = previousIncrementalChainReceipt;
	const std::string previousLocalVersion =
		mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
			displayVersion;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		displayVersion = "2.0.0";
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedArtifactCrc32.clear();
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalArtifactCrc32.clear();
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s.clear();
	OnlineUpdate::ResourcePackage olderOnlinePackage = sameVersionPackage;
	olderOnlinePackage.versionText = "1.0.0";
	OnlineUpdate::Catalog olderOnlineCatalog;
	olderOnlineCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(olderOnlinePackage.gameId),
		olderOnlinePackage);
	ResourceSelectScene newerLocalVersionScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		newerLocalVersionScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			newerLocalVersionScene, olderOnlineCatalog) &&
		GamepadEssentialUITestAccess::selectResourceEntry(
			newerLocalVersionScene,
			GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
				newerLocalVersionScene, olderOnlinePackage.gameId)) &&
		GamepadEssentialUITestAccess::selectedResourceKeepsNewerLocalVersion(
			newerLocalVersionScene),
		"a newer local resource is labelled as newer while keeping the explicit"
		" online-version action") && ok;
	newerLocalVersionScene.setRunning(true);
	GamepadEssentialUITestAccess::confirmSelectedResource(
		newerLocalVersionScene);
	ok = check(
		!GamepadEssentialUITestAccess::resourceSceneRunning(
			newerLocalVersionScene) &&
		!GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			newerLocalVersionScene),
		"entering a newer local resource skips the online downgrade prompt") && ok;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedArtifactCrc32 = olderOnlinePackage.crc32Hex;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalArtifactCrc32 =
			olderOnlinePackage.incrementalPackage->crc32Hex;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s =
			sameVersionFirstIncremental.crc32Hex + "," +
			sameVersionIncremental.crc32Hex;
	ok = check(
		GamepadEssentialUITestAccess::onlineVersionSelectionForcesFullPackage(
			newerLocalVersionScene),
		"explicitly selecting the older online version forces its full package"
		" even when local artifact receipts already match") && ok;
	GamepadEssentialUITestAccess::cancelResourceInstallConfirmation(
		newerLocalVersionScene);
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		displayVersion = previousLocalVersion;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedArtifactCrc32 = previousFullReceipt;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalArtifactCrc32 = previousIncrementalReceipt;
	mutablePacks[sameVersionLocalPackIndex].manifest.releaseMetadata.
		installedIncrementalChainCrc32s = previousIncrementalChainReceipt;
	OnlineUpdate::ResourcePackage incompatibleOnlinePackage = sameVersionPackage;
	incompatibleOnlinePackage.minimumEngineVersionText = "999.0.0";
	incompatibleOnlinePackage.minimumEngineVersion =
		ModRelease::parseSemanticVersion("999.0.0").version;
	OnlineUpdate::Catalog incompatibleOnlineCatalog;
	incompatibleOnlineCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(incompatibleOnlinePackage.gameId),
		incompatibleOnlinePackage);
	ResourceSelectScene compatibleLocalScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		compatibleLocalScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			compatibleLocalScene, incompatibleOnlineCatalog) &&
		GamepadEssentialUITestAccess::selectResourceEntry(
			compatibleLocalScene,
			GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
				compatibleLocalScene, incompatibleOnlinePackage.gameId)) &&
		!GamepadEssentialUITestAccess::resourceOnlineActionIsAvailable(
			compatibleLocalScene) &&
		GamepadEssentialUITestAccess::selectedResourceRunStatusContains(
			compatibleLocalScene, u8"更新资源需先更新主程序"),
		"an incompatible online update is unavailable and labelled as an update"
		" requirement rather than a local launch requirement") && ok;
	compatibleLocalScene.setRunning(true);
	GamepadEssentialUITestAccess::confirmSelectedResource(compatibleLocalScene);
	ok = check(
		!GamepadEssentialUITestAccess::resourceSceneRunning(compatibleLocalScene) &&
		!GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			compatibleLocalScene),
		"checking an incompatible online update still enters the compatible"
		" installed resource without an update prompt") && ok;
	incompatibleOnlinePackage.gameId = "ONLINE_REQUIRES_NEWER_ENGINE";
	incompatibleOnlineCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(incompatibleOnlinePackage.gameId),
		incompatibleOnlinePackage);
	ResourceSelectScene incompatibleOnlineOnlyScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		incompatibleOnlineOnlyScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			incompatibleOnlineOnlyScene, incompatibleOnlineCatalog) &&
		GamepadEssentialUITestAccess::selectResourceEntry(
			incompatibleOnlineOnlyScene,
			GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
				incompatibleOnlineOnlyScene, incompatibleOnlinePackage.gameId)) &&
		!GamepadEssentialUITestAccess::resourceOnlineActionIsAvailable(
			incompatibleOnlineOnlyScene),
		"an online-only resource requiring a newer engine cannot be downloaded") && ok;
	incompatibleOnlineOnlyScene.setRunning(true);
	GamepadEssentialUITestAccess::confirmSelectedResource(incompatibleOnlineOnlyScene);
	ok = check(
		GamepadEssentialUITestAccess::resourceSceneRunning(incompatibleOnlineOnlyScene) &&
		!GamepadEssentialUITestAccess::localEntryUpdatePromptIsVisible(
			incompatibleOnlineOnlyScene) &&
		GamepadEssentialUITestAccess::resourceCatalogStatusContains(
			incompatibleOnlineOnlyScene, u8"当前引擎版本过低"),
		"an incompatible online-only resource still blocks entry") && ok;
	const auto previousCompatibility =
		mutablePacks[sameVersionLocalPackIndex].compatibility;
	mutablePacks[sameVersionLocalPackIndex].compatibility.status =
		ModRelease::CompatibilityStatus::RequiresNewerEngine;
	ResourceSelectScene incompatibleLocalScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		incompatibleLocalScene, 800, 480);
	ok = check(
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			incompatibleLocalScene, sameVersionCatalog) &&
		GamepadEssentialUITestAccess::selectResourceEntry(
			incompatibleLocalScene,
			GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
				incompatibleLocalScene, sameVersionPackage.gameId)),
		"an incompatible installed resource stays visible") && ok;
	incompatibleLocalScene.setRunning(true);
	GamepadEssentialUITestAccess::confirmSelectedResource(incompatibleLocalScene);
	ok = check(
		GamepadEssentialUITestAccess::resourceSceneRunning(incompatibleLocalScene) &&
		GamepadEssentialUITestAccess::resourceCatalogStatusContains(
			incompatibleLocalScene, u8"当前引擎版本过低"),
		"a compatible online version does not bypass installed resource"
		" incompatibility") && ok;
	mutablePacks[sameVersionLocalPackIndex].compatibility = previousCompatibility;
	OnlineUpdate::Catalog testCatalog;
	ok = check(GamepadEssentialUITestAccess::importedPackageUsesStableDirectory(onlineCatalogScene),
		"local full import uses its declared directory and rejects traversal") && ok;
	OnlineUpdate::CommonPackage commonPackage;
	commonPackage.versionText = "1.0-test";
	commonPackage.artifactPath = "resources/common.zip";
	commonPackage.artifactSize = 4096;
	commonPackage.crc32Hex = "00000000";
	commonPackage.releaseNotes = "Common runtime fixture";
	testCatalog.commonPackage = commonPackage;
	OnlineUpdate::ResourcePackage localOnlinePackage;
	localOnlinePackage.gameId = packs.front().manifest.id;
	localOnlinePackage.installDirectory = "ignored_for_existing_resource";
	localOnlinePackage.displayName = "Online Local Match";
	localOnlinePackage.author = "Online Author";
	localOnlinePackage.versionText = "9.9-test";
	localOnlinePackage.artifactPath = "resources/local-match.zip";
	localOnlinePackage.artifactSize = 1024;
	localOnlinePackage.crc32Hex = "01010101";
	localOnlinePackage.releaseNotes = "Local resource update fixture";
	testCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(localOnlinePackage.gameId),
		localOnlinePackage);
	OnlineUpdate::ResourcePackage resourceOnlyPackage;
	resourceOnlyPackage.gameId = "ONLINE_SHARED_ONLY";
	resourceOnlyPackage.displayName = "Online Shared Only";
	resourceOnlyPackage.versionText = "1.0-test";
	resourceOnlyPackage.artifactPath = "resources/online-shared-only.zip";
	resourceOnlyPackage.artifactSize = 512;
	resourceOnlyPackage.crc32Hex = "02020202";
	resourceOnlyPackage.releaseNotes = "Dependency resource update fixture";
	resourceOnlyPackage.resourceOnly = true;
	resourceOnlyPackage.dependencyGameIds.push_back(
		localOnlinePackage.gameId);
	testCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(resourceOnlyPackage.gameId),
		resourceOnlyPackage);
	OnlineUpdate::ResourcePackage onlineOnlyPackage;
	onlineOnlyPackage.gameId = "ONLINE_TEST_ONLY";
	onlineOnlyPackage.displayName = "Online Only Test";
	onlineOnlyPackage.author = "Online Author";
	onlineOnlyPackage.versionText = "1.0-test";
	onlineOnlyPackage.releaseNotes = "Online-only resource fixture";
	onlineOnlyPackage.artifactPath = "resources/online-test-only-1.03.zip";
	onlineOnlyPackage.installDirectory = "online-test-only";
	onlineOnlyPackage.artifactSize = 2048;
	onlineOnlyPackage.crc32Hex = "03030303";
	onlineOnlyPackage.dependencyGameIds.push_back(
		resourceOnlyPackage.gameId);
	testCatalog.resourcePackages.emplace(
		OnlineUpdate::foldGameId(onlineOnlyPackage.gameId),
		onlineOnlyPackage);
	std::filesystem::path expectedLocalTarget =
		std::filesystem::u8path(packs.front().rootPath).lexically_normal();
	if (expectedLocalTarget.filename().empty())
	{
		expectedLocalTarget = expectedLocalTarget.parent_path();
	}
	const auto writableRoot = std::filesystem::weakly_canonical(
		std::filesystem::u8path(resourceManager.getWritableResourceCollectionRoot()));
	const bool localTargetIsWritable = std::filesystem::weakly_canonical(
		expectedLocalTarget).parent_path() == writableRoot;
	const std::string expectedLocalTargetName = localTargetIsWritable
		? expectedLocalTarget.filename().generic_u8string()
		: localOnlinePackage.installDirectory;
	const bool commonTargetExists = std::filesystem::exists(writableRoot / "common");
	const bool onlineCatalogApplied =
		GamepadEssentialUITestAccess::applyOnlineCatalog(
			onlineCatalogScene, std::move(testCatalog));
	const int localOnlineEntryIndex =
		GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
			onlineCatalogScene, localOnlinePackage.gameId);
	const int onlineOnlyEntryIndex =
		GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
			onlineCatalogScene, onlineOnlyPackage.gameId);
	const int resourceOnlyEntryIndex =
		GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
			onlineCatalogScene, resourceOnlyPackage.gameId);
	const bool onlineCatalogShapeReady =
		onlineCatalogApplied
		&& GamepadEssentialUITestAccess::resourceEntryCount(
				onlineCatalogScene) == playablePackCount + 1
		&& localOnlineEntryIndex >= 0
		&& onlineOnlyEntryIndex >= 0
		&& resourceOnlyEntryIndex < 0;
	ok = check(onlineCatalogShapeReady,
		"resource selection merges playable catalog entries and hides resource-only dependencies") && ok;
	const bool localOnlineEntryReady = onlineCatalogShapeReady
		&& GamepadEssentialUITestAccess::selectResourceEntry(
			onlineCatalogScene, localOnlineEntryIndex)
		&& GamepadEssentialUITestAccess::selectedResourceHasOnlineVersion(
			onlineCatalogScene, "9.9-test", false)
		&& GamepadEssentialUITestAccess::resourceOnlineActionIsAvailable(
			onlineCatalogScene);
	ok = check(localOnlineEntryReady,
		"an installed resource with an online package exposes its download action") && ok;
	const bool localDownloadConfirmationReady = localOnlineEntryReady
		&& GamepadEssentialUITestAccess::
			beginSelectedResourceDownloadConfirmation(onlineCatalogScene)
		&& GamepadEssentialUITestAccess::
			resourceInstallConfirmationItemCount(onlineCatalogScene) == 2
		&& GamepadEssentialUITestAccess::resourceInstallConfirmationKind(
			onlineCatalogScene, true, false, true)
		&& GamepadEssentialUITestAccess::resourceInstallConfirmationContains(
			onlineCatalogScene,
			localOnlinePackage.gameId,
			expectedLocalTargetName,
			localTargetIsWritable)
		&& GamepadEssentialUITestAccess::resourceInstallConfirmationContains(
			onlineCatalogScene, "common", "common", commonTargetExists)
		&& GamepadEssentialUITestAccess::
			resourceInstallConfirmationContainsReleaseNotes(
				onlineCatalogScene,
				localOnlinePackage.gameId,
				localOnlinePackage.releaseNotes)
		&& GamepadEssentialUITestAccess::
			resourceInstallConfirmationContainsReleaseNotes(
				onlineCatalogScene, "common", commonPackage.releaseNotes)
		&& GamepadEssentialUITestAccess::
			resourceInstallConfirmationUsesOnePagePerItem(onlineCatalogScene);
	ok = check(localDownloadConfirmationReady,
		"a resource download records its writable target and required common package") && ok;
	const bool localDownloadCancelled = localDownloadConfirmationReady
		&& GamepadEssentialUITestAccess::
			cancelResourceInstallWithTouchAcrossLayout(onlineCatalogScene);
	ok = check(localDownloadCancelled,
		"the resource download confirmation closes through its touch action") && ok;
	const bool onlineOnlyEntrySelected = localDownloadCancelled
		&& GamepadEssentialUITestAccess::selectResourceEntry(
			onlineCatalogScene, onlineOnlyEntryIndex);
	ok = check(onlineOnlyEntrySelected,
		"the merged list selects its online-only entry") && ok;
	const bool onlineOnlyDetailsReady = onlineOnlyEntrySelected
		&& GamepadEssentialUITestAccess::selectedResourceHasOnlineVersion(
			onlineCatalogScene, "1.0-test", true);
	ok = check(onlineOnlyDetailsReady,
		"the online-only entry exposes its catalog version in details") && ok;
	const bool onlineOnlyPresentationReady = onlineOnlyDetailsReady
		&& GamepadEssentialUITestAccess::resourceCardShowsOnlineOnlyStatus(
			onlineCatalogScene, onlineOnlyEntryIndex);
	ok = check(onlineOnlyPresentationReady,
		"an online-only resource is visibly marked as not downloaded") && ok;
	onlineCatalogScene.setRunning(true);
	ok = check(
		onlineCatalogScene.handleUIAction(UIAction::Confirm)
			&& GamepadEssentialUITestAccess::resourceSceneRunning(
				onlineCatalogScene)
			&& GamepadEssentialUITestAccess::
				resourceInstallConfirmationItemCount(onlineCatalogScene) == 4
			&& GamepadEssentialUITestAccess::resourceInstallConfirmationKind(
				onlineCatalogScene, false, false, true)
			&& GamepadEssentialUITestAccess::resourceInstallConfirmationContains(
				onlineCatalogScene,
				localOnlinePackage.gameId,
				expectedLocalTargetName,
				localTargetIsWritable)
			&& GamepadEssentialUITestAccess::resourceInstallConfirmationContains(
				onlineCatalogScene,
				resourceOnlyPackage.gameId,
				"online-shared-only",
				false)
			&& GamepadEssentialUITestAccess::resourceInstallConfirmationContains(
				onlineCatalogScene,
				onlineOnlyPackage.gameId,
				"online-test-only",
				false)
			&& GamepadEssentialUITestAccess::resourceInstallConfirmationContains(
				onlineCatalogScene, "common", "common", commonTargetExists)
			&& GamepadEssentialUITestAccess::
				resourceInstallConfirmationContainsReleaseNotes(
					onlineCatalogScene,
					resourceOnlyPackage.gameId,
					resourceOnlyPackage.releaseNotes)
			&& GamepadEssentialUITestAccess::
				resourceInstallConfirmationContainsReleaseNotes(
					onlineCatalogScene,
					onlineOnlyPackage.gameId,
					onlineOnlyPackage.releaseNotes),
		"confirming an online-only resource presents its complete dependency"
		" closure and required runtime files without leaving the"
		" resource-selection scene") && ok;
	ok = check(
		GamepadEssentialUITestAccess::
			startInvalidResourceInstallWithMouseAcrossLayout(onlineCatalogScene)
			&& GamepadEssentialUITestAccess::
				cancelResourceInstallConfirmation(onlineCatalogScene)
			&& GamepadEssentialUITestAccess::
				beginSelectedResourceDownloadConfirmation(onlineCatalogScene),
		"resource download confirm and cancel buttons preserve real mouse and"
		" touch presses across the layout pass between down and up frames") && ok;
	ok = check(
		GamepadEssentialUITestAccess::rejectMissingStagedResourceActivation(
			onlineCatalogScene)
			&& GamepadEssentialUITestAccess::resourceSceneRunning(
				onlineCatalogScene),
		"resource-selection activation fails visibly when no staged transaction"
		" exists and never closes the current scene") && ok;
	ok = check(
		GamepadEssentialUITestAccess::cancelResourceInstallConfirmation(
			onlineCatalogScene),
		"closing a resource activation failure restores direct local entry") && ok;
	ok = check(
		GamepadEssentialUITestAccess::presentCancelledResourceDownload(
			onlineCatalogScene),
		"cancelling a resource download hides modal actions and restores the"
		" current resource list") && ok;
#if !defined(__ANDROID__) && !defined(__APPLE__)
	const std::filesystem::path temporaryRoot =
		makeUniqueTestDirectory("jxqy_gamepad_resource_selection_test");
	std::error_code errorCode;
	std::filesystem::remove_all(temporaryRoot, errorCode);
	std::filesystem::create_directories(temporaryRoot, errorCode);
	const std::filesystem::path temporaryAssetsRoot =
		temporaryRoot / "assets";
	std::filesystem::create_directories(
		temporaryAssetsRoot, errorCode);
	File::setAssetsCollectionRoot(
		temporaryAssetsRoot.generic_string());

	ResourceSelectScene directEntryScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		directEntryScene, 800, 480);
	const int targetEntryIndex =
		GamepadEssentialUITestAccess::resourceEntryCount(directEntryScene) > 1
			? 1 : 0;
	const int targetPackIndex =
		GamepadEssentialUITestAccess::resourceEntryLocalPackIndex(
			directEntryScene, targetEntryIndex);
	const std::string expectedId = packs[targetPackIndex].manifest.id;
	const std::string expectedRootPath = packs[targetPackIndex].rootPath;
	directEntryScene.setRunning(true);
	const std::string activeRootBeforeStartup = resourceManager.getActiveResourceRoot();
	ok = check(
		GamepadEssentialUITestAccess::discardResourceStartupPointerEvents(
			directEntryScene, targetEntryIndex)
			&& resourceManager.getActiveResourceRoot() == activeRootBeforeStartup,
		"resource selection discards queued startup mouse and touch clicks,"
		" ignores an unmatched touch release, and preserves quit, resize, and key events") && ok;
	const bool directEntryDispatched =
		GamepadEssentialUITestAccess::dispatchRealResourceCardClick(
			directEntryScene, targetEntryIndex);
	ok = check(directEntryDispatched,
		"resource card click selects the requested production pack") && ok;
	ok = check(
		!GamepadEssentialUITestAccess::resourceSceneRunning(directEntryScene),
		"resource card click directly enters an installed production pack") && ok;
	ok = check(resourceManager.getActiveManifest().id == expectedId,
		"resource card click activates the selected production pack") && ok;
	std::unique_ptr<char[]> selectionData;
	int selectionLength = 0;
	const bool selectionRead = File::readSharedApplicationFile(
		"save/system/resource_selection.ini",
		selectionData,
		selectionLength,
		16 * 1024);
	if (selectionRead && selectionData != nullptr)
	{
		INIReader selection(selectionData);
		ok = check(selection.Get("ResourceSelection", "Id", "") == expectedId
			&& selection.Get("ResourceSelection", "RootPath", "") == expectedRootPath,
			"resource card direct entry persists the selected pack only in the"
			" temporary collection")
			&& ok;
	}
	else
	{
		ok = check(false,
			"resource selection writes its temporary recent-selection record") && ok;
	}
	ResourceSelectScene semanticConfirmScene;
	GamepadEssentialUITestAccess::prepareResourceSelection(
		semanticConfirmScene, 800, 480);
	const int semanticTargetEntryIndex =
		GamepadEssentialUITestAccess::resourceEntryIndexByGameId(
			semanticConfirmScene, expectedId);
	for (int index = 0; index < semanticTargetEntryIndex; index++)
	{
		semanticConfirmScene.handleUIAction(UIAction::NavigateDown);
	}
	semanticConfirmScene.setRunning(true);
	ok = check(
		semanticConfirmScene.handleUIAction(UIAction::Confirm)
			&& !GamepadEssentialUITestAccess::resourceSceneRunning(
				semanticConfirmScene)
			&& resourceManager.getActiveManifest().id == expectedId,
		"keyboard and gamepad confirm activate the highlighted resource from"
		" the list") && ok;
	File::setAssetsCollectionRoot(previousAssetsCollectionRoot);
	ok = check(resourceManager.setActiveResourcePackById("JXQY2"),
		"resource selection test restores the default production pack") && ok;
	std::filesystem::remove_all(temporaryRoot, errorCode);
#else
	// Mobile and Apple shared application files live under the platform
	// writable base rather than the injected collection root. Do not confirm in
	// this host-side contract because it must never touch a real user profile.
	ok = check(resourceManager.setActiveResourcePackById("JXQY2"),
		"resource selection test keeps the default production pack") && ok;
#endif
#if defined(__ANDROID__) || \
	defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	Config::externalResourcesEnabled = originalExternalResourcesEnabled;
#endif
	return ok;
}

bool testTargetLifeBarLayout()
{
	const auto root = makeUniqueTestDirectory("jxqy_target_life_bar");
	std::filesystem::create_directories(root / "ini/ui/npcinfo");
	File::setActiveResourceRoot(root.generic_string());
	const auto settings = [](const NpcInfoPanel& panel)
	{
		return GamepadEssentialUITestAccess::targetLifeBarSettings(panel);
	};
	bool ok = check(settings(NpcInfoPanel()) == std::array<int, 4>{140, 18, 0, 50},
		"target life bar defaults to fifty pixels below the viewport top");
	const auto file = root / "ini/ui/npcinfo/window.ini";
	std::ofstream(file, std::ios::binary) << "[Init]\nWidth=300\nHeight=25\nAlignX=-12\nAlignY=73\n";
	ok = check(settings(NpcInfoPanel()) == std::array<int, 4>{300, 25, -12, 73},
		"MOD target life bar overrides its size and offsets through the resource route") && ok;
	std::ofstream(file, std::ios::binary) << "[Init]\nWidth=-1\nHeight=25\nAlignY=73\n";
	ok = check(settings(NpcInfoPanel()) == std::array<int, 4>{140, 18, 0, 50},
		"invalid target life bar dimensions retain the default layout") && ok;
	File::setActiveResourceRoot("");
	std::error_code error;
	std::filesystem::remove_all(root, error);
	return ok;
}

bool testResourceSelectionFooterRendering(const std::filesystem::path& assetsRoot)
{
	const auto fixture = makeUniqueTestDirectory("jxqy-save-import-ui");
	const auto source = fixture / "save" / "test_mod";
	const auto archive = fixture / "preview.zip";
	const SavePackage::GameIdentity game{ "TEST_MOD", u8"测试模组较长名称的存档导入确认", "test_mod", "1.0.0" };
	SavePackage::Package singleSlot, allSlots, onlySlotAll;
	std::string error;
	for (int slot = 1; slot <= SavePackage::AutomaticSlot; ++slot)
	{
		std::filesystem::create_directories(source / SavePackage::slotDirectory(slot));
		std::ofstream stream(source / SavePackage::slotDirectory(slot) / "game.ini", std::ios::binary);
		stream << "[Save]\nEngineVersion=" << JxqyBuildVersion::EngineVersion << "\nResourceVersion=1.0.0\n";
	}
	{
		std::ofstream player(source / "rpg1/player0.ini", std::ios::binary);
		player << "[Player]\nLife=98765\n";
	}
	std::filesystem::create_directories(source / "shot");
	std::filesystem::copy_file(assetsRoot / "engine/config/logo.png", source / "shot/rpg1.png");
	const auto onlySlotSource = fixture / "single-slot-source/save/test_mod";
	std::filesystem::create_directories(onlySlotSource);
	std::filesystem::copy(source / "rpg1", onlySlotSource / "rpg1", std::filesystem::copy_options::recursive);
	std::filesystem::copy(source / "shot", onlySlotSource / "shot", std::filesystem::copy_options::recursive);
	const bool packagesReady = SavePackage::write(onlySlotSource, game, SavePackage::AllSlots, archive.u8string(), error) &&
		SavePackage::read(archive.u8string(), onlySlotAll, error) &&
		SavePackage::write(source, game, 1, archive.u8string(), error) &&
		SavePackage::read(archive.u8string(), singleSlot, error) &&
		SavePackage::write(source, game, SavePackage::AllSlots, archive.u8string(), error) &&
		SavePackage::read(archive.u8string(), allSlots, error);
	if (!check(packagesReady, "prepare actual single-slot and all-slot import previews: " + error)) return false;
	for (int slot : { 1, SavePackage::AutomaticSlot })
	{
		const auto directory = fixture / "save/jxqy2" / SavePackage::slotDirectory(slot);
		std::filesystem::create_directories(directory);
		std::filesystem::copy_file(source / SavePackage::slotDirectory(slot) / "game.ini", directory / "game.ini");
	}
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad("JXQY Resource Footer Pad");
	Engine* engine = Engine::getInstance();
	auto& input = const_cast<GameInput::PhysicalInputManager&>(engine->inputActions());
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
	const bool initializeTtf = TTF_WasInit() == 0;
	if (!check(inputScope.isInitialized() && (!initializeTtf || TTF_Init()),
		"initialize offscreen resource footer input and font rendering")) return false;
	int previousWidth = 0, previousHeight = 0;
	engine->getWindowSize(previousWidth, previousHeight);
	engine->setFontName((assetsRoot / "engine/font/font.ttf").string());
	const auto previousStateParent = File::getUserDataRoot();
	File::setPlatformStateParentForTests(fixture.u8string());
	bool ok = true;
	for (const Point size : {
		Point{DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT},
		Point{MOBILE_DEFAULT_WINDOW_WIDTH, MOBILE_DEFAULT_WINDOW_HEIGHT},
		Point{1000, 500}, Point{800, 600}, Point{800, 480}, Point{640, 480},
		Point{400, 480}, Point{800, 360}, Point{400, 360} })
	{
		auto surface = make_shared_surface(SDL_CreateSurface(size.x, size.y, SDL_PIXELFORMAT_ARGB8888));
		SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
		if (!check(renderer != nullptr, "create a resource footer software renderer"))
		{
			ok = false;
			break;
		}
		auto previousRenderer = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
		GamepadEssentialUITestAccess::setLogicalSize(size.x, size.y);
		{
			auto scene = std::make_shared<GamepadEssentialUITestAccess::CapturedResourceScene>();
			GamepadEssentialUITestAccess::prepareResourceSelection(*scene, size.x, size.y);
			HeadlessPhysicalInputTest::ScopedRunningOwner owner(scene);
			GamepadEssentialUITestAccess::dispatchResourceListPointer(*scene);
			GamepadEssentialUITestAccess::drawResourceSelection(*scene);
			const Rect fullPanel = GamepadEssentialUITestAccess::resourcePanelRect(*scene);
			std::uint64_t now = SDL_GetTicks();
			HeadlessPhysicalInputTest::FrameDriver driver(input, now,
				[]() { return dispatchPhysicalUIActions(Engine::getInstance()); }, {});
			driver.runFrame();
			ok = check(driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN),
				"physical navigation activates resource footer prompts") && ok;
			GamepadEssentialUITestAccess::drawResourceSelection(*scene);
			const auto prompt = GamepadEssentialUITestAccess::resourcePromptOptions(*scene);
			const Rect panel = GamepadEssentialUITestAccess::resourcePanelRect(*scene);
			ok = check(GamepadEssentialUITestAccess::resourceExternalLinksStayVisible(*scene) &&
				prompt.y >= panel.y && prompt.y + prompt.height <= panel.y + panel.h && panel.h == fullPanel.h,
				"the prompt fits the existing footer without shrinking the resource panel") && ok;
			const auto changedPixels = [&](const Rect& rect)
			{
				if (!scene->beforePrompt || !scene->afterPrompt) return -1;
				int count = 0;
				for (int y = rect.y; y < rect.y + rect.h; ++y)
				{
					for (int x = rect.x; x < rect.x + rect.w; ++x)
					{
						Uint8 r, g, b, a, cr, cg, cb, ca;
						if (!SDL_ReadSurfacePixel(scene->beforePrompt.get(), x, y, &r, &g, &b, &a) ||
							!SDL_ReadSurfacePixel(scene->afterPrompt.get(), x, y, &cr, &cg, &cb, &ca)) return -1;
						if (r != cr || g != cg || b != cb || a != ca) ++count;
					}
				}
				return count;
			};
			int linkChanges = 0;
			for (const Rect& link : GamepadEssentialUITestAccess::resourceExternalLinkRects(*scene))
			{
				const int changes = changedPixels(link);
				ok = check(changes == 0, "the final prompt draw leaves every external-link pixel intact") && ok;
				linkChanges += changes;
			}
			const int promptChanges = changedPixels({ prompt.x, prompt.y, prompt.width, prompt.height });
			ok = check(promptChanges > 100, "the final composition actually contains a rendered controller bar") && ok;
			ok = check(changedPixels({ 0, 0, size.x, size.y }) == promptChanges,
				"all prompt glyphs and background stay inside the dedicated footer area") && ok;
			std::cout << "ResourceFooterPixels size=" << size.x << 'x' << size.y
				<< " links=" << linkChanges << " prompt=" << promptChanges << std::endl;
			if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				std::filesystem::create_directories(std::filesystem::u8path(directory));
				const auto path = std::filesystem::u8path(directory) / ("resource-footer-" +
					std::to_string(size.x) + "x" + std::to_string(size.y) + ".png");
				ok = check(scene->afterPrompt && IMG_SavePNG(scene->afterPrompt.get(), path.string().c_str()),
					"save actual resource footer composition") && ok;
			}
			GamepadEssentialUITestAccess::dispatchResourceKeyboardFrame(*scene, KEY_DOWN);
			GamepadEssentialUITestAccess::drawResourceSelection(*scene);
			ok = check(GamepadEssentialUITestAccess::resourcePanelRect(*scene).h == fullPanel.h &&
				changedPixels({ 0, 0, size.x, size.y }) == 0,
				"keyboard takeover restores full height and removes the prompt bar") && ok;
			GamepadEssentialUITestAccess::dispatchResourceListPointer(*scene);
			GamepadEssentialUITestAccess::drawResourceSelection(*scene);
			ok = check(GamepadEssentialUITestAccess::resourcePanelRect(*scene).h == fullPanel.h,
				"pointer takeover retains the full resource panel height") && ok;
			const bool desktopDefault = size.x == DEFAULT_WINDOW_WIDTH && size.y == DEFAULT_WINDOW_HEIGHT;
			const bool mobileDefault = size.x == MOBILE_DEFAULT_WINDOW_WIDTH && size.y == MOBILE_DEFAULT_WINDOW_HEIGHT;
			if (desktopDefault || mobileDefault || (size.x == 640 && size.y == 480))
			{
				ok = check(GamepadEssentialUITestAccess::resourceDescriptionPaging(*scene, driver, gamepad),
					"description entry, last page and isolated paging at " +
					std::to_string(size.x) + "x" + std::to_string(size.y)) && ok;
			}
			driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP);
			ok = check(GamepadEssentialUITestAccess::auditResourceSurfaces(*scene),
				"resource selection rendered surfaces and return paths") && ok;
			ok = check(GamepadEssentialUITestAccess::saveTransferControls(*scene),
				"save transfer controls fit compact layouts, support navigation and allow first import") && ok;
			ok = check(driver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP),
				"save transfer responds to physical navigation") && ok;
			GamepadEssentialUITestAccess::drawResourceSelection(*scene);
			ok = check(GamepadEssentialUITestAccess::saveTransferPromptDoesNotCoverControls(*scene),
				"save management controls remain above controller prompts") && ok;
			if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				const auto path = std::filesystem::u8path(directory) / ("save-management-" +
					std::to_string(size.x) + "x" + std::to_string(size.y) + ".png");
				ok = check(scene->afterPrompt && IMG_SavePNG(scene->afterPrompt.get(), path.string().c_str()),
					"save management offscreen composition") && ok;
			}
			for (const auto* package : { &singleSlot, &allSlots })
			{
				ok = check(GamepadEssentialUITestAccess::previewSaveImport(*scene, *package),
					"import preview keeps target and overwrite text above controls") && ok;
				GamepadEssentialUITestAccess::drawResourceSelection(*scene);
				if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
				{
					const auto path = std::filesystem::u8path(directory) / ("save-import-" +
						std::to_string(package->slots().size()) + "-" +
						std::to_string(size.x) + "x" + std::to_string(size.y) + ".png");
					ok = check(scene->afterPrompt && IMG_SavePNG(scene->afterPrompt.get(), path.string().c_str()),
						"save import confirmation offscreen composition") && ok;
				}
			}
			if (size.x == 800 && size.y == 480)
			{
				ok = check(GamepadEssentialUITestAccess::resourceProgressReplacesPreviousText(),
					"install progress reuses the current texture and releases it on close") && ok;
				for (const auto* package : { &singleSlot, &onlySlotAll })
				{
					ok = check(GamepadEssentialUITestAccess::importedSaveIsReadableInGame(*scene, *package),
						"single export and all export with one slot reach the runtime load menu and screenshot") && ok;
				}
			}
		}
		GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer);
		SDL_DestroyRenderer(renderer);
	}
	File::setPlatformStateParentForTests(previousStateParent);
	std::filesystem::remove_all(fixture);
	GamepadEssentialUITestAccess::setLogicalSize(previousWidth, previousHeight);
	engine->setFontName("");
	if (initializeTtf) TTF_Quit();
	return check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"resource footer composition never initializes SDL video or opens a window") && ok;
}

bool testResourceSelectionPhysicalFirstAction()
{
	bool ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"resource selection physical-link test started without SDL video");
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad(
		"JXQY Resource Selection Focus Pad");
	auto& inputManager = const_cast<GameInput::PhysicalInputManager&>(
		Engine::getInstance()->inputActions());
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(inputManager);
	if (!check(inputScope.isInitialized(),
		"resource selection physical input manager initialized"))
	{
		return false;
	}

	auto scene = std::make_shared<ResourceSelectScene>();
	GamepadEssentialUITestAccess::prepareResourceSelection(*scene, 800, 480);
	HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(scene);
	const std::string activeRootBeforeNavigation =
		ResourceManager::instance().getActiveResourceRoot();
	ok = check(!inputManager.hasActiveGamepad()
		&& !GamepadEssentialUITestAccess::resourceListFocused(*scene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(*scene)
		&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(*scene) == 0,
		"resource selection keeps the default candidate visible while the"
		" connected pad is still inactive") && ok;

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	HeadlessPhysicalInputTest::FrameDriver frameDriver(
		inputManager,
		nowMilliseconds,
		[]()
		{
			return dispatchPhysicalUIActions(Engine::getInstance());
		},
		{});
	frameDriver.runFrame();
	bool navigatePressed = false;
	bool navigateConsumed = false;
	HeadlessPhysicalInputTest::FrameCallbacks callbacks;
	callbacks.afterInputUpdate =
		[&navigatePressed](const GameInput::PhysicalInputManager& frameInputManager)
	{
		navigatePressed = frameInputManager.wasActionPressed(
			GameInput::InputAction::NavigateDown);
	};
	callbacks.afterDispatch =
		[&navigateConsumed, &inputManager](bool)
	{
		navigateConsumed = !inputManager.wasActionPressed(
			GameInput::InputAction::NavigateDown);
	};
	const bool dispatched = frameDriver.tapButton(
		gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN, callbacks);
	ok = check(navigatePressed
		&& navigateConsumed
		&& dispatched
		&& inputManager.hasActiveGamepad()
		&& GamepadEssentialUITestAccess::resourceListFocused(*scene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(*scene)
		&& GamepadEssentialUITestAccess::selectedResourceIndex(*scene) == 1
		&& GamepadEssentialUITestAccess::resourceDetailMatchesSelection(
			*scene, 1)
		&& ResourceManager::instance().getActiveResourceRoot()
			== activeRootBeforeNavigation,
		"resource selection restores focus, previews details, and performs the"
		" first physical item step without activating the MOD") && ok;

	ok = check(GamepadEssentialUITestAccess::dispatchResourceListPointer(*scene)
		&& !GamepadEssentialUITestAccess::resourceListFocused(*scene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(*scene)
		&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(*scene) == 1,
		"resource selection pointer takeover hides physical focus but preserves"
		" the current selection frame") && ok;
	ok = check(frameDriver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)
		&& GamepadEssentialUITestAccess::resourceListFocused(*scene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(*scene)
		&& GamepadEssentialUITestAccess::selectedResourceIndex(*scene) == 2
		&& GamepadEssentialUITestAccess::resourceDetailMatchesSelection(
			*scene, 2)
		&& ResourceManager::instance().getActiveResourceRoot()
			== activeRootBeforeNavigation,
		"resource selection replays the first physical action after pointer"
		" takeover and refreshes details without activating the MOD") && ok;

	inputManager.shutdown();
	GamepadEssentialUITestAccess::synchronizeResourceFocusWithInput(*scene);
	ok = check(!GamepadEssentialUITestAccess::resourceListFocused(*scene)
		&& GamepadEssentialUITestAccess::resourceSelectionIndicatorVisible(*scene)
		&& GamepadEssentialUITestAccess::presentedSelectedResourceIndex(*scene) == 2,
		"resource selection hides physical focus after active-pad removal while"
		" preserving the current selection frame") && ok;
	ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"resource selection physical-link test initialized SDL video") && ok;
	return ok;
}

bool testTitleAspectFitLayout()
{
	const auto root = makeUniqueTestDirectory("jxqy-title-layout");
	const auto titleDirectory = root / "ini/ui/title";
	std::filesystem::create_directories(titleDirectory);
	const std::array<const char*, 4> names = { "initBtn", "loadBtn", "teamBtn", "exitBtn" };
	const std::array<Rect, 4> sourceRects = {{ {35, 25, 60, 20}, {205, 50, 60, 20},
		{65, 135, 60, 20}, {175, 180, 60, 20} }};
	{
		std::ofstream menu(titleDirectory / "title.menu.ini", std::ios::binary);
		menu << "[menu]\nwindow=ini/ui/title/window.ini\n";
		for (std::size_t index = 0; index < names.size(); ++index)
		{
			menu << "[component" << index + 1 << "]\ntype=Button\nname=" << names[index]
				<< "\nfile=ini/ui/title/" << names[index] << ".ini\n";
			std::ofstream button(titleDirectory / (std::string(names[index]) + ".ini"), std::ios::binary);
			button << "[Init]\nLeft=" << sourceRects[index].x << "\nTop=" << sourceRects[index].y
				<< "\nWidth=60\nHeight=20\nStretch=false\nImage=title-button.png\n";
		}
	}
	const auto writeImage = [&](const char* name, int width, int height, Uint8 red, Uint8 green, Uint8 blue)
	{
		auto image = make_shared_surface(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888));
		return image && SDL_FillSurfaceRect(image.get(), nullptr, SDL_MapSurfaceRGB(image.get(), red, green, blue))
			&& IMG_SavePNG(image.get(), (root / name).string().c_str());
	};
	bool ok = check(writeImage("title-background.png", 320, 240, 32, 64, 96)
		&& writeImage("title-button.png", 60, 20, 220, 40, 20), "prepare title layout images");
	auto surface = make_shared_surface(SDL_CreateSurface(1100, 900, SDL_PIXELFORMAT_ARGB8888));
	SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	if (!check(renderer != nullptr, "create the title layout software renderer"))
	{
		std::filesystem::remove_all(root);
		return false;
	}
	Engine* engine = Engine::getInstance();
	int previousWidth = 0, previousHeight = 0;
	engine->getWindowSize(previousWidth, previousHeight);
	const auto previousRoot = File::getActiveResourceRoot();
	auto previousRenderer = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
	File::setActiveResourceRoot(root.generic_string());
	for (const char* alignment : { "alCenter", "alClient" })
	{
		std::ofstream(titleDirectory / "window.ini", std::ios::binary)
			<< "[Init]\nWidth=320\nHeight=240\nAlign=" << alignment
			<< "\nAlignX=17\nAlignY=-11\nStretch=false\nScaleChildren=false\nImage=title-background.png\n";
		GamepadEssentialUITestAccess::setLogicalSize(320, 240);
		Title title(true);
		title.init();
		for (const Point size : { Point{1100, 500}, Point{400, 900}, Point{240, 180}, Point{960, 720}, Point{320, 240} })
		{
			GamepadEssentialUITestAccess::setLogicalSize(size.x, size.y);
			GamepadEssentialUITestAccess::resizeElementTree(title, size.x, size.y);
			const float scale = std::min(size.x / 320.0f, size.y / 240.0f);
			const int left = (size.x - static_cast<int>(std::round(320 * scale))) / 2;
			const int top = (size.y - static_cast<int>(std::round(240 * scale))) / 2;
			// This fixture verifies the authored title layer beneath the separate
			// viewport overlay, including deliberately tiny overlapping layouts.
			title.getComponentByName<Button>("resourceListButton")->visible = false;
			engine->renderClear(0, 0, 0, 255);
			title.drawAll();
			auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			const auto hasColor = [&](Point point, Uint8 red, Uint8 green, Uint8 blue)
			{
				Uint8 r = 0, g = 0, b = 0, a = 0;
				return pixels && SDL_ReadSurfacePixel(pixels.get(), point.x, point.y, &r, &g, &b, &a)
					&& std::abs(r - red) <= 2 && std::abs(g - green) <= 2 && std::abs(b - blue) <= 2;
			};
			for (const Point corner : { Point{4, 4}, Point{316, 236} })
			{
				ok = check(hasColor({left + static_cast<int>(corner.x * scale), top + static_cast<int>(corner.y * scale)}, 32, 64, 96),
					"title background fits and centers its authored canvas after resize") && ok;
			}
			for (std::size_t index = 0; index < names.size(); ++index)
			{
				const Rect& source = sourceRects[index];
				const Rect expected = { left + static_cast<int>(source.x * scale), top + static_cast<int>(source.y * scale),
					static_cast<int>(source.w * scale), static_cast<int>(source.h * scale) };
				const auto button = title.getComponentByName<Button>(names[index]);
				ok = check(button && button->rect.x == expected.x && button->rect.y == expected.y
					&& button->rect.w == expected.w && button->rect.h == expected.h,
					"title buttons preserve their authored relative layout on wide, tall and small viewports") && ok;
				ok = check(hasColor({expected.x + 3, expected.y + 3}, 220, 40, 20)
					&& hasColor({expected.x + expected.w - 4, expected.y + expected.h - 4}, 220, 40, 20)
					&& hasColor({expected.x + expected.w + 3, expected.y + expected.h / 2}, 32, 64, 96),
					"title button images scale to the same bounds as their hit rectangles") && ok;
				if (index == names.size() - 1)
				{
					for (bool touch : {false, true})
					{
						ok = check(!GamepadEssentialUITestAccess::clickTitleAt(title,
							{expected.x + expected.w + 3, expected.y + expected.h / 2}, touch)
							&& GamepadEssentialUITestAccess::clickTitleAt(title,
								{expected.x + expected.w - 4, expected.y + expected.h - 4}, touch),
							"mouse and touch activate the resized title button only inside its rendered bounds") && ok;
					}
				}
			}
		}
		title.freeResource();
		title.tryCleanRes();
	}
	File::setActiveResourceRoot(previousRoot);
	GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	GamepadEssentialUITestAccess::setLogicalSize(previousWidth, previousHeight);
	std::filesystem::remove_all(root);
	return ok;
}

bool testTitleController(const ResourcePackExpectation& resourcePack)
{
	bool ok = true;
	Engine* engine = Engine::getInstance();
	engine->setWindowSize(1100, 500);
	Title title(true);
	title.init();
	const auto newGame = title.getComponentByName<Button>("initBtn");
	const auto loadGame = title.getComponentByName<Button>("loadBtn");
	const auto team = title.getComponentByName<Button>("teamBtn");
	const auto exit = title.getComponentByName<Button>("exitBtn");
	const auto resourceList = title.getComponentByName<Button>("resourceListButton");
	const auto systemNotice =
		GamepadEssentialUITestAccess::titleSystemNotice(title);
	const bool complete = newGame != nullptr && loadGame != nullptr
		&& team != nullptr && exit != nullptr && resourceList != nullptr && systemNotice != nullptr;
	if (!checkPack(complete, resourcePack,
		"title loads the four authored actions and universal resource-list action"))
	{
		engine->setWindowSize(800, 600);
		return false;
	}

	constexpr float MobileTitleScale = 500.0f / 480.0f;
	const int fittedTitleWidth = static_cast<int>(std::round(640 * MobileTitleScale));
	const int fittedTitleOffsetX = (1100 - fittedTitleWidth) / 2;
	const Rect& sourceRect = resourcePack.titleNewGameRect;
	ok = checkPack(title.keepAspect && title.fadeMirroredBars &&
		title.baseWidth == 640 &&
		title.baseHeight == 480 &&
		newGame->rect.x == static_cast<int>(sourceRect.x * MobileTitleScale)
			+ fittedTitleOffsetX &&
		newGame->rect.y == static_cast<int>(sourceRect.y * MobileTitleScale) &&
		newGame->rect.w == static_cast<int>(sourceRect.w * MobileTitleScale) &&
		newGame->rect.h == static_cast<int>(sourceRect.h * MobileTitleScale),
		resourcePack,
		"title background and buttons share the 640x480 aspect-fit transform"
		" on a wide mobile viewport") && ok;
	ok = checkPack(newGame->stretch && loadGame->stretch && team->stretch && exit->stretch,
		resourcePack, "title images scale with their transformed hit rectangles") && ok;

	title.setTime(1000);
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_MOUSEDOWN, MBC_MOUSE_LEFT, 275, 125, false));
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_MOUSEDOWN, MBC_MOUSE_RIGHT, 550, 250, false));
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_FINGERDOWN, 37, 825, 375, false));
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_FINGERDOWN, 38, 1100, 500, false));
	const auto& pointerRipples =
		GamepadEssentialUITestAccess::titlePointerRipples(title);
	ok = checkPack(
		pointerRipples.size() == 2 &&
		std::abs(pointerRipples[0].normalizedX - 0.25f) < 0.001f &&
		std::abs(pointerRipples[0].normalizedY - 0.25f) < 0.001f &&
		std::abs(pointerRipples[1].normalizedX - 0.75f) < 0.001f &&
		std::abs(pointerRipples[1].normalizedY - 0.75f) < 0.001f,
		resourcePack,
		"title records left-mouse and finger ripple origins without accepting"
		" right-button or out-of-bounds presses") && ok;
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_FINGERDOWN, 39, 550, 125, false));
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_FINGERDOWN, 40, 550, 250, false));
	GamepadEssentialUITestAccess::previewTitlePointerEvent(
		title,
		AEvent(ET_FINGERDOWN, 41, 550, 375, false));
	const auto& boundedPointerRipples =
		GamepadEssentialUITestAccess::titlePointerRipples(title);
	ok = checkPack(
		boundedPointerRipples.size() == 4 &&
		std::abs(boundedPointerRipples.front().normalizedX - 0.25f) < 0.001f,
		resourcePack,
		"title bounds simultaneous ripples without abruptly replacing an"
		" active wave") && ok;
	title.setTime(
		1000 + AspectFitLayout::PointerRippleDurationMilliseconds);
	GamepadEssentialUITestAccess::removeExpiredTitlePointerRipples(title);
	ok = checkPack(
		GamepadEssentialUITestAccess::titlePointerRipples(title).empty(),
		resourcePack,
		"title removes pointer ripples after their bounded lifetime") && ok;

	const std::vector<std::shared_ptr<Button>> order =
		{ newGame, loadGame, team, exit, resourceList };
	ok = checkPack(
		GamepadEssentialUITestAccess::focusedTitleControl(title) == newGame,
		resourcePack,
		"title defaults to new game") && ok;
	for (std::size_t index = 1; index <= order.size(); index++)
	{
		ok = checkPack(title.handleUIAction(UIAction::NavigateDown)
			&& GamepadEssentialUITestAccess::focusedTitleControl(title)
				== order[index % order.size()],
			resourcePack,
			"title follows and wraps its visible vertical action order") && ok;
	}
	ok = checkPack(title.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedTitleControl(title) == resourceList,
		resourcePack,
		"title wraps upward from new game to the resource-list action") && ok;
	ok = checkPack(!title.handleUIAction(UIAction::Cancel)
		&& GamepadEssentialUITestAccess::focusedTitleControl(title) == resourceList,
		resourcePack,
		"title leaves cancel unhandled") && ok;

	GamepadEssentialUITestAccess::showTitleSceneFailureNotice(
		title,
		{},
		3,
		false,
		true);
	ok = checkPack(
		!systemNotice->visible && systemNotice->currentMessage.empty(),
		resourcePack,
		"title does not report an ordinary return without a failure reason") && ok;

	GamepadEssentialUITestAccess::showTitleSceneFailureNotice(
		title,
		u8"玩家存档 player3.ini 缺少 Init 段",
		3,
		false,
		true);
	ok = checkPack(
		systemNotice->visible &&
			systemNotice->currentMessage ==
				u8"系统：读档失败（存档槽 3）：玩家存档 player3.ini 缺少 Init 段",
		resourcePack,
		"title reports the selected save slot and concrete load failure") && ok;
	systemNotice->dismiss();
	GamepadEssentialUITestAccess::showTitleSceneFailureNotice(
		title,
		u8"地图切换提交失败",
		3,
		false,
		false);
	ok = checkPack(
		systemNotice->visible &&
			systemNotice->currentMessage ==
				u8"系统：游戏运行失败：地图切换提交失败",
		resourcePack,
		"title does not mislabel a later runtime failure as a save-slot load failure") && ok;
	systemNotice->dismiss();
	ok = checkPack(
		!systemNotice->visible && systemNotice->currentMessage.empty(),
		resourcePack,
		"title failure notices can be dismissed before the next loading transition") && ok;

	ok = checkPack(title.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedTitleControl(title) == exit,
		resourcePack, "title can still focus the separate application-exit action") && ok;
	title.setRunning(true);
	ok = checkPack(title.handleUIAction(UIAction::Confirm)
		&& (title.result & erExit) != 0,
		resourcePack,
		"title confirms exit without entering a scene run loop") && ok;
	engine->setWindowSize(800, 600);
	return ok;
}

bool testTitleResourceListEntry(const ResourcePackExpectation& resourcePack)
{
	bool ok = true;
	auto* engine = Engine::getInstance();
	auto surface = make_shared_surface(SDL_CreateSurface(1280, 800, SDL_PIXELFORMAT_ARGB8888));
	auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	if (!checkPack(renderer != nullptr, resourcePack, "create title return renderer")) return false;
	auto* previousRenderer = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
	{
		auto title = std::make_shared<Title>(true);
		title->init();
		for (const Point viewport : { Point{1280,720}, Point{800,600}, Point{640,480}, Point{1100,500}, Point{400,800} })
		{
			GamepadEssentialUITestAccess::setLogicalSize(viewport.x, viewport.y);
			GamepadEssentialUITestAccess::resizeElementTree(*title, viewport.x, viewport.y);
			const auto button = title->getComponentByName<Button>("resourceListButton");
			if (!checkPack(button != nullptr, resourcePack, "all title layouts have the resource-list action"))
			{
				ok = false;
				continue;
			}
			Rect rectangle = button->rect;
			ok = checkPack(rectangle.x == viewport.x - 152 && rectangle.y == 16
				&& rectangle.w == 136 && rectangle.h == 44
				&& GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(*title, button)
				&& button->getPriority() > GamepadEssentialUITestAccess::titleLoadingFadeMask(*title)->getPriority(),
				resourcePack, "return entry stays in viewport coordinates after same-instance resize and below modal overlays") && ok;

			title->setTime(1000);
			engine->renderClear(0, 0, 0, 255);
			title->drawAll();
			auto composed = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			button->visible = false;
			engine->renderClear(0, 0, 0, 255);
			title->drawAll();
			auto baseline = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			button->visible = true;
			std::size_t changedInside = 0, changedOutside = 0;
			if (composed && baseline)
			{
				for (int y = 0; y < viewport.y; ++y)
				{
					const auto* actual = static_cast<const Uint8*>(composed->pixels) + y * composed->pitch;
					const auto* original = static_cast<const Uint8*>(baseline->pixels) + y * baseline->pitch;
					for (int x = 0; x < viewport.x; ++x)
					{
						if (std::memcmp(actual + x * 4, original + x * 4, 4) == 0) continue;
						if (rectangle.PointInRect(x, y)) ++changedInside;
						else ++changedOutside;
					}
				}
			}
			ok = checkPack(composed && baseline && changedOutside == 0 && changedInside > 0
				&& changedInside < static_cast<std::size_t>(rectangle.w * rectangle.h / 2),
				resourcePack, "the idle return caption is visible over the title artwork and only inside its hit rectangle") && ok;
			if (viewport.x == 1280)
			{
				const auto backgroundMatches = [&](int alpha)
				{
					engine->renderClear(0, 0, 0, 255);
					title->drawAll();
					const SDL_Rect area = { rectangle.x, rectangle.y, rectangle.w, rectangle.h };
					auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, &area));
					const auto expected = [alpha](int channel) { return (channel * (255 - alpha) + 236 * alpha) / 255; };
					for (const Point point : { Point{0, 0}, Point{5, 5}, Point{rectangle.w - 1, rectangle.h - 1} })
					{
						Uint8 r, g, b, a, baseR, baseG, baseB, baseA;
						if (!baseline || !SDL_ReadSurfacePixel(baseline.get(), rectangle.x + point.x, rectangle.y + point.y,
								&baseR, &baseG, &baseB, &baseA)
							|| !pixels || !SDL_ReadSurfacePixel(pixels.get(), point.x, point.y, &r, &g, &b, &a)
							|| std::abs(r - expected(baseR)) > 2 || std::abs(g - expected(baseG)) > 2 || std::abs(b - expected(baseB)) > 2)
						{
							return false;
						}
					}
					return true;
				};
				ok = checkPack(backgroundMatches(0), resourcePack, "the idle return button has a transparent fill and border") && ok;
				button->touchingID = TOUCH_MOUSEID;
				ok = checkPack(backgroundMatches(41), resourcePack, "hover blends neutral gray-white over the artwork") && ok;
				button->touchingDownID = TOUCH_MOUSEID;
				ok = checkPack(backgroundMatches(61), resourcePack, "press increases the same neutral highlight") && ok;
				button->touchingDownID = button->touchingID = TOUCH_UNTOUCHEDID;
				button->setFocused(true);
				ok = checkPack(backgroundMatches(41), resourcePack, "navigation focus uses the hover highlight") && ok;
				button->setFocused(false);
			}
			if (const char* artifacts = std::getenv("JXQY_TEST_TITLE_RETURN_ARTIFACT_DIRECTORY"))
			{
				const auto output = std::filesystem::u8path(artifacts);
				std::filesystem::create_directories(output);
				auto clipped = composed ? make_shared_surface(SDL_CreateSurfaceFrom(viewport.x, viewport.y,
					composed->format, composed->pixels, composed->pitch)) : nullptr;
				const auto path = output / (std::string(resourcePack.id) + (Config::useQingyuUi ? "-qingyu-" : "-original-")
					+ std::to_string(viewport.x) + "x" + std::to_string(viewport.y) + ".png");
				ok = checkPack(clipped && IMG_SavePNG(clipped.get(), path.u8string().c_str()),
					resourcePack, "save actual composed title return frame") && ok;
			}
			for (bool touch : {false, true})
			{
				(void)GamepadEssentialUITestAccess::clickTitleAt(*title,
					{rectangle.x - 1, rectangle.y + rectangle.h / 2}, touch);
				ok = checkPack((title->getResult() & erReturnToResourceSelect) == 0,
					resourcePack, "outside pointer does not return to the list") && ok;
				(void)GamepadEssentialUITestAccess::clickTitleAt(*title,
					{rectangle.x + rectangle.w / 2, rectangle.y + rectangle.h / 2}, touch);
				ok = checkPack(title->getResult() == erReturnToResourceSelect && !title->isRunLoopActive(),
					resourcePack, "mouse and touch return to the list without requesting application exit") && ok;
			}
		}
		title->init();
		title->setRunning(true);
		ok = checkPack(dispatchKeyboardUIAction(AEvent(ET_KEYDOWN, KEY_UP, 0, 0, false), *title)
			&& GamepadEssentialUITestAccess::focusedTitleControl(*title) == title->getComponentByName<Button>("resourceListButton")
			&& dispatchKeyboardUIAction(AEvent(ET_KEYDOWN, KEY_RETURN, 0, 0, false), *title)
			&& title->getResult() == erReturnToResourceSelect,
			resourcePack, "keyboard can select and confirm the universal return action") && ok;
	}
	{
		ResourceSelectScene selection(resourcePack.id);
		GamepadEssentialUITestAccess::prepareResourceSelection(selection, 800, 600);
		ok = checkPack(GamepadEssentialUITestAccess::selectedResourceGameId(selection) == resourcePack.id,
			resourcePack, "returning resource list selects the current game or MOD") && ok;
	}
	GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	GamepadEssentialUITestAccess::setLogicalSize(800, 600);
	return ok;
}

bool testPublishedModTitleResources(ResourceManager& resourceManager)
{
	const char* packIds[] = {
		"JXQY2",
		"YYCS",
		"JIAN_ER_GAI_CHENGHE_1_041",
		"JIANGHU_YUCHEN_1_03",
		"JIANGHU_YUCHEN_2",
		"XIAOXIANGXING_1_022",
		"XINYUE_WUHEN_3_0",
		"YUEMEIER_WAIZHUAN_1_053",
	};
	std::map<std::string, _shared_imp> titleImages;
	bool ok = true;
	for (const char* packId : packIds)
	{
		if (!resourceManager.setActiveResourcePackById(packId))
		{
			ok = check(false,
				std::string(packId) + " published title pack is available") && ok;
			continue;
		}
		Title title(true);
		title.init();
		titleImages[packId] = title.impImage;
		ok = check(title.impImage != nullptr && !title.impImage->frame.empty(),
			std::string(packId) + " loads a non-empty title background package") && ok;
	}

	ok = check(
		titleImages["JIANGHU_YUCHEN_1_03"] != nullptr &&
			titleImages["JIANGHU_YUCHEN_1_03"] != titleImages["YYCS"] &&
			titleImages["JIANGHU_YUCHEN_2"] != titleImages["JIANGHU_YUCHEN_1_03"] &&
			titleImages["XIAOXIANGXING_1_022"] != titleImages["YYCS"],
		"local MOD title backgrounds do not reuse another resource pack's cache entry") && ok;
	return check(resourceManager.setActiveResourcePackById("JXQY2"),
		"published title resource test restores JXQY2") && ok;
}

bool testRunningModalSubtreeSurvivesConfigDrivenResize(
	const ResourcePackExpectation& resourcePack)
{
	bool ok = true;
	Engine* engine = Engine::getInstance();
	engine->setWindowSize(1024, 720);

	auto verifyResize =
		[&ok, &resourcePack](
			Element& parent,
			const PElement& runningChild,
			const std::string& relationship)
		{
			parent.addChild(runningChild);
			HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(
				runningChild);
			GamepadEssentialUITestAccess::resizeElementTree(
				parent, 1024, 720);

			const std::size_t directChildCount = static_cast<std::size_t>(
				std::count_if(
					parent.children.begin(),
					parent.children.end(),
					[&runningChild](const PElement& child)
					{
						return child.get() == runningChild.get();
					}));
			ok = checkPack(
				runningChild->parent == &parent
					&& directChildCount == 1
					&& Element::isCurrentRunOwner(runningChild.get())
					&& Element::currentRunOwnerBlocksParentInput(),
				resourcePack,
				relationship
					+ " keeps the active dynamic child attached exactly once"
					" and preserves the nested input barrier across resize")
				&& ok;
		};

	{
		auto system = std::make_shared<System>();
		auto saveLoad = std::make_shared<SaveLoad>(true, true);
		saveLoad->setPriority(0);
		verifyResize(*system, saveLoad, "system to save-load");
	}
	{
		auto system = std::make_shared<System>();
		auto option = std::make_shared<Option>();
		option->setPriority(epMax);
		verifyResize(*system, option, "system to option");
	}
	{
		auto title = std::make_shared<Title>(true);
		title->init();
		auto saveLoad = std::make_shared<SaveLoad>(false, true);
		saveLoad->setPriority(epMax + 2);
		verifyResize(*title, saveLoad, "title to save-load");
		const auto newGame = title->getComponentByName<Button>("initBtn");
		const auto loadingFadeMask =
			GamepadEssentialUITestAccess::titleLoadingFadeMask(*title);
		const auto systemNotice =
			GamepadEssentialUITestAccess::titleSystemNotice(*title);
		const auto weather = GamepadEssentialUITestAccess::titleWeather(*title);
		ok = checkPack(
			loadingFadeMask != nullptr && systemNotice != nullptr &&
			weather != nullptr &&
			GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(
				*title, saveLoad) &&
			GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(
				*title, loadingFadeMask) &&
			GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(
				*title, systemNotice) &&
			!GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(
				*title, weather) &&
			!GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(
				*title, newGame) &&
			systemNotice->getPriority() <
				loadingFadeMask->getPriority() &&
			loadingFadeMask->getPriority() <
				saveLoad->getPriority() &&
			saveLoad->getPriority() < weather->getPriority() &&
			!loadingFadeMask->visible && !systemNotice->visible,
			resourcePack,
			"title defers save-load, loading fade, and the hidden system notice"
			" in ascending overlay order without lifting weather or ordinary"
			" controls out of the mirrored composition") && ok;
	}

	engine->setWindowSize(800, 600);
	return ok;
}

bool testTitlePhysicalExitLink()
{
	bool ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"title physical-link test started without SDL video");
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad(
		"JXQY Essential UI Title Pad");
	auto title = std::make_shared<Title>(true);
	title->init();
	const auto newGame = title->getComponentByName<Button>("initBtn");
	const auto loadGame = title->getComponentByName<Button>("loadBtn");
	const auto team = title->getComponentByName<Button>("teamBtn");
	const auto exit = title->getComponentByName<Button>("exitBtn");
	if (!check(newGame != nullptr && loadGame != nullptr
		&& team != nullptr && exit != nullptr,
		"title physical-link fixture loaded all four production actions"))
	{
		return false;
	}

	auto& inputManager = const_cast<GameInput::PhysicalInputManager&>(
		Engine::getInstance()->inputActions());
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(
		inputManager);
	HeadlessPhysicalInputTest::ScopedRunningOwner runningOwner(title);
	ok = check(inputScope.isInitialized(),
		"title physical-link input manager initialized") && ok;
	if (!inputScope.isInitialized())
	{
		return false;
	}

	std::uint64_t nowMilliseconds = SDL_GetTicks();
	HeadlessPhysicalInputTest::FrameDriver frameDriver(
		inputManager,
		nowMilliseconds,
		[]()
		{
			return dispatchPhysicalUIActions(Engine::getInstance());
		},
		{});
	frameDriver.runFrame();
	const std::vector<std::shared_ptr<Button>> expectedFocusOrder =
		{ loadGame, team, exit };
	for (std::size_t index = 0; index < expectedFocusOrder.size(); index++)
	{
		bool navigatePressed = false;
		HeadlessPhysicalInputTest::FrameCallbacks callbacks;
		callbacks.afterInputUpdate =
			[&navigatePressed](
				const GameInput::PhysicalInputManager& frameInputManager)
		{
			navigatePressed = frameInputManager.wasActionPressed(
				GameInput::InputAction::NavigateDown);
		};
		const bool dispatched = frameDriver.tapButton(
			gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN, callbacks);
		ok = check(navigatePressed
			&& dispatched
			&& expectedFocusOrder[index]->isFocused()
			&& title->getResult() == erNone,
			"physical D-pad down did not follow the safe title focus path at step "
				+ std::to_string(index + 1)) && ok;
	}

	title->setRunning(true);
	bool confirmPressed = false;
	bool confirmConsumed = false;
	HeadlessPhysicalInputTest::FrameCallbacks confirmCallbacks;
	confirmCallbacks.afterInputUpdate =
		[&confirmPressed](
			const GameInput::PhysicalInputManager& frameInputManager)
	{
		confirmPressed = frameInputManager.wasActionPressed(
			GameInput::InputAction::Confirm);
	};
	confirmCallbacks.afterDispatch =
		[&confirmConsumed, &inputManager](bool)
	{
		confirmConsumed = !inputManager.wasActionPressed(
			GameInput::InputAction::Confirm);
	};
	const bool confirmDispatched = frameDriver.tapButton(
		gamepad, SDL_GAMEPAD_BUTTON_SOUTH, confirmCallbacks);
	ok = check(confirmPressed
		&& confirmDispatched
		&& (title->getResult() & erExit) != 0
		&& confirmConsumed,
		"physical A did not consume Confirm on the focused safe exit action") && ok;

	title->init();
	title->setRunning(true);
	ok = check(frameDriver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP)
		&& GamepadEssentialUITestAccess::focusedTitleControl(*title) ==
			title->getComponentByName<Button>("resourceListButton")
		&& frameDriver.tapButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH)
		&& title->getResult() == erReturnToResourceSelect
		&& !title->isRunLoopActive(),
		"physical D-pad and A return to the list through the production semantic input path") && ok;
	ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"title physical-link test initialized SDL video") && ok;
	return ok;
}

bool testActionOnlyModalSurfaces()
{
	bool ok = true;
	ok = check(
		GamepadEssentialUITestAccess::titleTeamFadeAlpha(0xD0, 0) == 0
			&& GamepadEssentialUITestAccess::titleTeamFadeAlpha(0xD0, 500) == 42
			&& GamepadEssentialUITestAccess::titleTeamFadeAlpha(0xD0, 1000) == 169
			&& GamepadEssentialUITestAccess::titleTeamFadeAlpha(0xA0, 1000) == 100,
		"title team fade composes raster and texture alpha consistently") && ok;
	TitleTeam videoTeamPage(
		"team.avi");
	ok = check(
		GamepadEssentialUITestAccess::prepareVideoTitleTeam(videoTeamPage)
			&& GamepadEssentialUITestAccess::isVideoOnlyTitleTeam(
				videoTeamPage),
		"title team video owns the full screen without an engine-credit"
		" or text overlay") && ok;
	videoTeamPage.setRunning(true);
	ok = check(
		videoTeamPage.handleUIAction(UIAction::Confirm)
			&& !GamepadEssentialUITestAccess::isTitleTeamRunning(
				videoTeamPage),
		"title team full-screen video handles controller confirmation as"
		" a skip action") && ok;
	videoTeamPage.setRunning(true);
	ok = check(
		GamepadEssentialUITestAccess::dispatchTitleTeamKey(
			videoTeamPage, KEY_RETURN)
			&& !GamepadEssentialUITestAccess::isTitleTeamRunning(
				videoTeamPage),
		"title team full-screen video handles Enter as a skip action") && ok;
	videoTeamPage.setRunning(true);
	ok = check(
		GamepadEssentialUITestAccess::dispatchTitleTeamKey(
			videoTeamPage, KEY_SPACE)
			&& !GamepadEssentialUITestAccess::isTitleTeamRunning(
				videoTeamPage),
		"title team full-screen video handles Space as a skip action") && ok;
	videoTeamPage.setRunning(true);
	videoTeamPage.vp->result = erVideoStopped;
	videoTeamPage.onChildCallBack(videoTeamPage.vp);
	ok = check(
		!GamepadEssentialUITestAccess::isTitleTeamRunning(videoTeamPage),
		"title team full-screen video closes when its player reports"
		" completion") && ok;
	videoTeamPage.setRunning(true);
	GamepadEssentialUITestAccess::updateTitleTeam(videoTeamPage);
	ok = check(
		!GamepadEssentialUITestAccess::isTitleTeamRunning(videoTeamPage),
		"title team full-screen video fails closed when video loading"
		" produces no player") && ok;
	videoTeamPage.freeResource();

	TitleTeam combinedTeamPage("team.avi", "Resource-pack Team information");
	ok = check(
		GamepadEssentialUITestAccess::prepareVideoTitleTeam(combinedTeamPage)
			&& GamepadEssentialUITestAccess::isFullScreenVideoAndTextTitleTeam(
				combinedTeamPage),
		"title team keeps an explicitly configured video full-screen when"
		" Team-info is also present") && ok;
	combinedTeamPage.freeResource();

	TitleTeam teamPage("", "Controller modal surface text");
	teamPage.setRunning(true);
	ok = check(
		teamPage.handleUIAction(UIAction::NavigateDown),
		"title team surface handles controller scrolling without"
		" creating a fake focus target") && ok;
	ok = check(
		teamPage.handleUIAction(UIAction::Confirm),
		"title team surface handles controller confirmation as close") && ok;

	VideoPage videoPage;
	videoPage.setRunning(true);
	ok = check(
		videoPage.handleUIAction(UIAction::Cancel)
			&& (videoPage.getResult() & erVideoStopped) != 0,
		"video playback handles controller cancel as a skip action") && ok;
	return ok;
}

bool testGoodsCooldownRendering(const ResourcePackExpectation& resourcePack,
	GameManager& gameManager, SDL_Renderer& renderer)
{
	auto& bottom = *gameManager.menu->bottomMenu;
	auto& bag = *gameManager.menu->goodsMenu;
	if (!checkPack(bottom.goodsItem[0] && !bag.item.empty() && bag.item[0], resourcePack,
		"real bottom and bag goods slots are available")) return false;

	const int quickIndex = gameManager.goodsManager.bottomIndex(0);
	const int bagIndex = gameManager.goodsManager.storeBegin();
	auto& quick = gameManager.goodsManager.goodsList[quickIndex];
	auto& stored = gameManager.goodsManager.goodsList[bagIndex];
	const auto previousQuick = quick;
	const auto previousStored = stored;
	const bool previousBagVisibility = bag.visible;
	const bool previousTouchVisibility = gameManager.controller->areTouchControlsVisible();
	gameManager.controller->setTouchControlsVisible(false);
	bag.visible = true;

	GoodsInfo fixture;
	fixture.iniFile = "test-cooling-medicine.ini";
	fixture.number = 3;
	fixture.goods = std::make_shared<Goods>();
	fixture.goods->kind = gkDrug;
	fixture.goods->icon = "asf/ui/qingyu/panel.png";
	fixture.goods->coldMilliSeconds = 10000;
	quick = stored = fixture;
	bottom.updateGoodsItem(0);
	bag.updateGoods();
	const std::array<std::shared_ptr<Item>, 2> slots{ bottom.goodsItem[0], bag.item[0] };
	const auto capture = [&]()
	{
		std::array<_shared_surface, 2> frames;
		for (std::size_t i = 0; i < slots.size(); ++i)
		{
			Engine::getInstance()->renderClear(83, 99, 125, 255);
			slots[i]->onDraw();
			const auto& rect = slots[i]->rect;
			const SDL_Rect region{ rect.x, rect.y, rect.w, rect.h };
			frames[i] = make_shared_surface(SDL_RenderReadPixels(&renderer, &region));
		}
		return frames;
	};
	const auto samePixels = [](const _shared_surface& first, const _shared_surface& second)
	{
		if (!first || !second || first->format != second->format || first->w != second->w || first->h != second->h)
		{
			return false;
		}
		const int rowBytes = first->w * SDL_BYTESPERPIXEL(first->format);
		for (int y = 0; y < first->h; ++y)
		{
			if (std::memcmp(static_cast<const char*>(first->pixels) + y * first->pitch,
				static_cast<const char*>(second->pixels) + y * second->pitch, rowBytes) != 0) return false;
		}
		return true;
	};

	const auto idle = capture();
	quick.remainColdMilliseconds = stored.remainColdMilliseconds = 5000;
	GamepadEssentialUITestAccess::updateGoodsCooldownSurfaces(bottom, bag);
	const auto active = capture();
	bool ok = true;
	for (std::size_t i = 0; i < slots.size(); ++i)
	{
		ok = checkPack(slots[i]->impImage && slots[i]->getStr() == "3" && slots[i]->cooldownFraction == 0.5f
			&& idle[i] && active[i] && !samePixels(idle[i], active[i]), resourcePack,
			"medicine cooldown changes the real slot pixels and preserves quantity with virtual controls hidden") && ok;
	}
	gameManager.goodsManager.updateColdTimes(5000);
	GamepadEssentialUITestAccess::updateGoodsCooldownSurfaces(bottom, bag);
	const auto expired = capture();
	for (std::size_t i = 0; i < slots.size(); ++i)
	{
		ok = checkPack(slots[i]->getStr() == "3" && slots[i]->cooldownFraction == 0.0f
			&& samePixels(idle[i], expired[i]), resourcePack,
			"expired medicine cooldown restores the unmasked slot pixels and quantity") && ok;
	}

	quick = previousQuick;
	stored = previousStored;
	bag.visible = previousBagVisibility;
	gameManager.controller->setTouchControlsVisible(previousTouchVisibility);
	return ok;
}

bool testTimerRendering(const ResourcePackExpectation& resourcePack,
	GameManager& gameManager, const std::filesystem::path& assetsRoot)
{
	const bool initializeTtf = TTF_WasInit() == 0;
	if (!checkPack(!initializeTtf || TTF_Init(), resourcePack, "initialize countdown font rendering")) return false;
	auto* engine = Engine::getInstance();
	int previousWidth = 0, previousHeight = 0;
	engine->getWindowSize(previousWidth, previousHeight);
	engine->setFontName((assetsRoot / "engine/font/font.ttf").u8string());
	const auto previousMenu = gameManager.menu;
	previousMenu->freeResource();
	BaseComponent().tryCleanRes();
	bool ok = true;
	for (const Point size : { Point{640, 480}, Point{1280, 720}, Point{400, 360} })
	{
		auto surface = make_shared_surface(SDL_CreateSurface(size.x, size.y, SDL_PIXELFORMAT_ARGB8888));
		auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
		if (!checkPack(renderer != nullptr, resourcePack, "create countdown software renderer"))
		{
			ok = false;
			continue;
		}
		auto* previousRenderer = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
		GamepadEssentialUITestAccess::setLogicalSize(size.x, size.y);
		gameManager.menu = std::make_shared<MenuController>();
		gameManager.menu->init();
		gameManager.scriptAPI.openTimeLimit(61);
		auto label = gameManager.menu->timerMenu->getComponentByName<Label>("timeLabel");
		if (checkPack(label != nullptr, resourcePack, "rendered countdown has its text component"))
		{
			label->visible = false;
			engine->renderClear(0, 0, 0, 255);
			gameManager.menu->drawAll();
			auto withoutText = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			label->visible = true;
			engine->renderClear(0, 0, 0, 255);
			gameManager.menu->drawAll();
			auto withText = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
			int changedPixels = 0;
			if (withoutText && withText)
			{
				for (int y = std::max(0, label->rect.y); y < std::min(size.y, label->rect.y + label->rect.h); ++y)
				{
					for (int x = std::max(0, label->rect.x); x < std::min(size.x, label->rect.x + label->rect.w); ++x)
					{
						Uint8 before[4]{}, after[4]{};
						SDL_ReadSurfacePixel(withoutText.get(), x, y, &before[0], &before[1], &before[2], &before[3]);
						SDL_ReadSurfacePixel(withText.get(), x, y, &after[0], &after[1], &after[2], &after[3]);
						if (!std::equal(std::begin(before), std::end(before), std::begin(after))) ++changedPixels;
					}
				}
			}
			ok = checkPack(changedPixels > 10, resourcePack,
				"countdown text remains visible in the composed HUD frame") && ok;
			gameManager.menu->timerMenu->updateTime(60);
			ok = checkPack(label->getStr() == u8"01分00秒", resourcePack,
				"countdown text refreshes as the remaining seconds change") && ok;
			if (const char* artifacts = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
			{
				const auto directory = std::filesystem::u8path(artifacts);
				std::filesystem::create_directories(directory);
				const std::string fileName = std::string("timer-") + resourcePack.id
					+ (Config::useQingyuUi ? "-qingyu-" : "-original-")
					+ std::to_string(size.x) + "x" + std::to_string(size.y) + ".png";
				ok = checkPack(withText && IMG_SavePNG(withText.get(), (directory / fileName).u8string().c_str()),
					resourcePack, "save composed countdown frame") && ok;
			}
		}
		else ok = false;
		gameManager.scriptAPI.closeTimeLimit();
		const std::string_view packId(resourcePack.id);
		if (size.x == 640 && (packId == "JXQY2" || packId == "YYCS" || packId == "XJXQY"))
		{
			ok = testGoodsCooldownRendering(resourcePack, gameManager, *renderer) && ok;
		}
		label = nullptr;
		gameManager.menu = previousMenu;
		BaseComponent().tryCleanRes();
		GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer);
		SDL_DestroyRenderer(renderer);
	}
	GamepadEssentialUITestAccess::setLogicalSize(previousWidth, previousHeight);
	engine->setFontName("");
	if (initializeTtf) TTF_Quit();
	return ok;
}

bool testStoryMessagePlacement(const ResourcePackExpectation& pack, GameManager& game)
{
	auto& menu = *game.menu;
	auto& box = *menu.messageBox;
	auto& dialog = *menu.dialog;
	auto& choice = *menu.chooseMenu;
	const bool qingyu = game.global.feature.qingyuUi;
	const Rect home = box.rect;
	const Rect text = box.label->rect;
	const Rect originalChoice = choice.rect;
	int width = 0, height = 0;
	Engine::getInstance()->getWindowSize(width, height);
	const auto overlaps = [](const Rect& a, const Rect& b)
	{
		return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
	};
	const auto atHome = [&]()
	{
		return box.rect.x == home.x && box.rect.y == home.y &&
			box.label->rect.x == text.x && box.label->rect.y == text.y;
	};
	box.setTime(100);
	box.showMessage(u8"得到书信", 1000);
	dialog.visible = true;
	box.onUpdate();
	bool ok = checkPack(box.visible && !overlaps(box.rect, dialog.rect) &&
		(overlaps(home, dialog.rect) ? box.rect.y + box.rect.h <= dialog.rect.y : atHome()) &&
		box.label->rect.x - box.rect.x == text.x - home.x &&
		box.label->rect.y - box.rect.y == text.y - home.y,
		pack, "dialog opening after a reward moves the whole panel only on overlap");
	dialog.visible = false;
	box.onUpdate();
	ok = checkPack(atHome() && box.beginTime == 100, pack,
		"closing the dialog restores the authored position without restarting the message") && ok;

	choice.visible = true;
	choice.rect = home;
	box.onUpdate();
	ok = checkPack(box.visible && !overlaps(box.rect, choice.rect) && box.rect.y >= 0 &&
		box.rect.y + box.rect.h <= height, pack, "choice panel avoids the active message") && ok;
	if (home.x + home.w < width)
	{
		choice.rect = { 0, 0, width - home.w, height };
		box.onUpdate();
		ok = checkPack(box.visible && box.rect.x == width - home.w &&
			box.label->rect.x - box.rect.x == text.x - home.x, pack,
			"a tall custom choice can leave exactly enough space for the message beside it") && ok;
	}
	choice.rect = { 0, 0, width, height };
	box.setTime(300);
	box.onUpdate();
	ok = checkPack(!box.visible && box.showed, pack,
		"a full-screen choice defers the reward instead of obscuring the options") && ok;
	box.setTime(5300);
	choice.visible = false;
	choice.rect = originalChoice;
	box.onUpdate();
	ok = checkPack(box.visible && atHome() && box.beginTime == 5100, pack,
		"time without space does not consume the remaining message lifetime") && ok;

	menu.showMessage(u8"学会武功", 300);
	menu.showMessage(u8"一二三四五六七八九");
	GamepadEssentialUITestAccess::resizeElementTree(box, width, height);
	ok = checkPack(box.visible && box.currentMessage == (qingyu ? u8"得到书信" : u8"一二三四五六七八九")
		&& box.label->getStr() == box.currentMessage, pack,
		"only Qingyu queues consecutive ordinary messages, including through resize") && ok;
	if (qingyu)
	{
		box.setTime(6101);
		box.onUpdate();
		ok = checkPack(box.visible && box.currentMessage == u8"学会武功" &&
			box.showinUTime == 300 && box.beginTime == 6101, pack,
			"queued messages keep explicit durations starting when displayed") && ok;
		box.setTime(6402);
		box.onUpdate();
	}
	ok = checkPack(box.currentMessage == u8"一二三四五六七八九" && box.showinUTime == 2250 &&
		box.label->getStr() == box.currentMessage, pack, "default text duration applies to the last reward") && ok;
	box.setTime(box.beginTime + box.showinUTime + 1);
	box.onUpdate();
	return checkPack(!box.visible && !box.showed, pack, "ordinary reward sequence ends") && ok;
}

bool testDisplayOnlyAndPassiveSurfaceContracts(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	gameManager.menu->init();
	MenuController& menu = *gameManager.menu;
	bool ok = checkPack(
		menu.stateMenu != nullptr
			&& menu.messageBox != nullptr
			&& menu.systemNotice != nullptr
			&& menu.scriptMessages != nullptr
			&& menu.timerMenu != nullptr
			&& menu.toolTip != nullptr
			&& menu.npcInfoPanel != nullptr
			&& menu.bottomMenu != nullptr,
		resourcePack,
		"production menu creation path instantiates every display-only overlay");
	if (!ok)
	{
		return false;
	}
	if (!Config::useQingyuUi && std::string(resourcePack.id) == "JXQY2")
	{
		auto lifeLabel = menu.stateMenu->getComponentByName<Label>("labLife");
		auto thewLabel = menu.stateMenu->getComponentByName<Label>("labThew");
		auto manaLabel = menu.stateMenu->getComponentByName<Label>("labMana");
		const int stateContentRight =
			menu.stateMenu->rect.x + menu.stateMenu->rect.w - 4;
		ok = checkPack(
			lifeLabel != nullptr && thewLabel != nullptr && manaLabel != nullptr &&
				lifeLabel->fontSize == 16 && lifeLabel->autoShrink &&
				thewLabel->fontSize == 16 && thewLabel->autoShrink &&
				manaLabel->fontSize == 16 && manaLabel->autoShrink &&
				lifeLabel->rect.x + lifeLabel->rect.w <= stateContentRight &&
				thewLabel->rect.x + thewLabel->rect.w <= stateContentRight &&
				manaLabel->rect.x + manaLabel->rect.w <= stateContentRight,
			resourcePack,
			"status values use compact adaptive text inside the panel boundary") && ok;
		ok = checkPack(
			menu.toolTip->name != nullptr && menu.toolTip->cost != nullptr &&
				menu.toolTip->intro1 != nullptr && menu.toolTip->intro2 != nullptr &&
				menu.toolTip->name->fontSize == 18 &&
				menu.toolTip->cost->fontSize == 18 &&
				menu.toolTip->intro1->fontSize == 16 &&
				menu.toolTip->intro2->fontSize == 16 &&
				menu.toolTip->intro2->fontSize * 4 <=
					menu.toolTip->intro2->rect.h,
			resourcePack,
			"item and skill tooltip text keeps four compact lines above the lower border") && ok;
	}
	ok = checkPack(
		menu.messageBox->parent == &menu
			&& menu.dialog != nullptr
			&& menu.dialog->parent == &menu
			&& menu.systemNotice != nullptr
			&& menu.systemNotice->parent == &menu
			&& menu.systemNotice->hasFont()
			&& menu.systemNotice->children.empty()
			&& menu.upMenu != nullptr
			&& menu.systemNotice->getPriority()
				< menu.dialog->getPriority()
			&& menu.messageBox->getPriority()
				< menu.dialog->getPriority()
			&& menu.dialog->getPriority()
				< menu.upMenu->getPriority()
			&& menu.systemNotice->rect.y
				< menu.messageBox->rect.y,
		resourcePack,
		"system and gameplay messages draw above story dialogs and the choice-menu parent")
		&& ok;

	menu.clearMenu();
	menu.cancelControllerInteraction();
	menu.messageBox->currentMessage.clear();
	gameManager.scriptAPI.showSystemMessage("script message one", 5000);
	gameManager.scriptAPI.showSystemMessage("script message two", 5000);
	ok = checkPack(menu.scriptMessages->parent == &menu && menu.scriptMessages->hasFont() &&
		!menu.scriptMessages->coverMouse && !menu.scriptMessages->needEvents &&
		menu.scriptMessages->currentMessage == "script message one\nscript message two" &&
		menu.messageBox->currentMessage.empty(), resourcePack,
		"production menu lifecycle creates a separate pass-through script-message stack") && ok;
	menu.scriptMessages->dismiss();
	ok = testStoryMessagePlacement(resourcePack, gameManager) && ok;
	menu.messageBox->showed = false;
	menu.messageBox->visible = false;
	const Rect messagePanelBeforePickup = menu.messageBox->rect;
	const Rect messageLabelBeforePickup = menu.messageBox->label
		? menu.messageBox->label->rect : Rect{};
	const int messageFontBeforePickup = menu.messageBox->label
		? menu.messageBox->label->fontSize : 0;
	const auto messageColorBeforePickup = menu.messageBox->label
		? menu.messageBox->label->color : 0;
	const int moneyBeforePickup = gameManager.player->money;
	gameManager.scriptAPI.addMoney(37);
	ok = checkPack(
		gameManager.player->money == moneyBeforePickup + 37
			&& menu.messageBox->currentMessage == u8"得到37两银子"
			&& menu.messageBox->visible
			&& menu.messageBox->showed
			&& menu.messageBox->label != nullptr
			&& menu.messageBox->label->visible
			&& menu.messageBox->label->activated
			&& menu.messageBox->label->getStr()
				== menu.messageBox->currentMessage,
		resourcePack,
		"script money pickup populates one visible message-box notification")
		&& ok;
	gameManager.player->money = 0;
	gameManager.scriptAPI.addMoney(std::numeric_limits<int>::min());
	if (gameManager.global.feature.qingyuUi)
	{
		menu.messageBox->setTime(menu.messageBox->beginTime + menu.messageBox->showinUTime + 1);
		menu.messageBox->onUpdate();
	}
	ok = checkPack(
		gameManager.player->money == 0
			&& menu.messageBox->currentMessage ==
				u8"失去2147483648两银子",
		resourcePack,
		"script money loss formats the full minimum integer without signed overflow")
		&& ok;
	if (resourcePack.layoutGameType == GAME_YYCS)
	{
		const Rect& panelRect = menu.messageBox->rect;
		const std::shared_ptr<Label>& messageLabel = menu.messageBox->label;
		const bool keepsConfiguredStyle = messageLabel != nullptr
			&& messageFontBeforePickup > 0
			&& messageLabel->fontSize == messageFontBeforePickup
			&& messageLabel->color == messageColorBeforePickup
			&& messageLabel->rect.w == messageLabelBeforePickup.w
			&& messageLabel->rect.h == messageLabelBeforePickup.h
			&& panelRect.w == messagePanelBeforePickup.w
			&& panelRect.h == messagePanelBeforePickup.h
			&& panelRect.y + panelRect.h <= menu.bottomMenu->rect.y;
		const bool usesBaseYycsStyle =
			std::string(resourcePack.id) != "YYCS" || Config::useQingyuUi
			|| (panelRect.x == 272 && panelRect.y == 435
				&& panelRect.w == 236 && panelRect.h == 94
				&& messageLabel != nullptr
				&& messageLabel->rect.x == 318 && messageLabel->rect.y == 467
				&& messageLabel->rect.w == 148 && messageLabel->rect.h == 50
				&& messageLabel->fontSize == 20
				&& messageLabel->color == 0xCC9B2216);
		ok = checkPack(
			keepsConfiguredStyle && usesBaseYycsStyle,
			resourcePack,
			"money notification stays above the bottom menu and preserves its text style")
			&& ok;

		gameManager.player->money = moneyBeforePickup;
		menu.messageBox->currentMessage.clear();
		menu.messageBox->showed = false;
		menu.messageBox->visible = false;
		gameManager.scriptAPI.runScript(u8"1级钱.txt");
		const int moneyGained =
			gameManager.player->money - moneyBeforePickup;
		std::unique_ptr<char[]> scriptContent;
		int scriptSize = 0;
		int minimumMoney = 0, maximumMoney = 0;
		const bool scriptRead = File::readFile(u8"script/common/1级钱.txt", scriptContent, scriptSize);
		const std::string moneyScript = scriptRead ? std::string(scriptContent.get(), scriptSize) : "";
		const auto randomMoney = moneyScript.find("addrandmoney(");
		const bool rangeRead = randomMoney != std::string::npos
			&& std::sscanf(moneyScript.c_str() + randomMoney, "addrandmoney(%d,%d)", &minimumMoney, &maximumMoney) == 2;
		ok = checkPack(
			rangeRead && moneyGained >= minimumMoney && moneyGained <= maximumMoney
				&& menu.messageBox->currentMessage ==
					u8"得到" + std::to_string(moneyGained) +
					u8"两银子"
				&& menu.messageBox->visible
				&& menu.messageBox->showed,
			resourcePack,
			"level-one defeated-NPC money script increases money and shows the matching pickup message")
			&& ok;
	}
	gameManager.player->money = moneyBeforePickup;
	menu.messageBox->currentMessage.clear();
	menu.messageBox->showed = false;
	menu.messageBox->visible = false;
	menu.stateMenu->visible = true;
	menu.stateMenu->updateLabel();
	const auto stateFocusCandidates = menu.stateMenu->controllerFocusCandidates();
	const bool expectedStateFocus = gameManager.global.attributePointRules.enabled
		? stateFocusCandidates.size() == 1
			&& std::dynamic_pointer_cast<FlatTextButton>(stateFocusCandidates.front()) != nullptr
		: stateFocusCandidates.empty();
	ok = checkPack(menu.stateMenu->needEvents
			&& menu.blocksWorldInput()
			&& !menu.blocksWorldPointerInput()
			&& expectedStateFocus,
		resourcePack,
		"state surface without companions blocks world semantics, preserves uncovered"
		" pointer input, and only offers the enabled attribute allocation action") && ok;
	menu.stateMenu->visible = false;

	menu.messageBox->showMessage("controller passive overlay", 1000);
	menu.showSystemNotice("controller system overlay", 1000);
	menu.timerMenu->startTimer(61);
	int previousWidth = 0, previousHeight = 0;
	Engine::getInstance()->getWindowSize(previousWidth, previousHeight);
	for (const Point size : { Point{640, 480}, Point{1280, 720}, Point{400, 360} })
	{
		GamepadEssentialUITestAccess::setLogicalSize(size.x, size.y);
		GamepadEssentialUITestAccess::resizeElementTree(*menu.timerMenu, size.x, size.y);
		gameManager.scriptAPI.openTimeLimit(61);
		auto label = menu.timerMenu->getComponentByName<Label>("timeLabel");
		ok = checkPack(label != nullptr && label->getStr() == u8"01分01秒"
				&& label->rect.w > 0 && label->rect.h > 0
				&& label->rect.x >= 0 && label->rect.y >= 0
				&& label->rect.x + label->rect.w <= size.x
				&& label->rect.y + label->rect.h <= size.y,
			resourcePack, "countdown has a configured text component inside each viewport") && ok;
		gameManager.scriptAPI.hideTimerWnd();
		ok = checkPack(!menu.timerMenu->visible && gameManager.timerStarted,
			resourcePack, "hiding the countdown preserves the running timer") && ok;
		gameManager.scriptAPI.closeTimeLimit();
		ok = checkPack(!menu.timerMenu->visible && !gameManager.timerStarted,
			resourcePack, "closing the countdown stops the timer") && ok;
	}
	GamepadEssentialUITestAccess::setLogicalSize(previousWidth, previousHeight);
	GamepadEssentialUITestAccess::resizeElementTree(*menu.timerMenu, previousWidth, previousHeight);
	gameManager.scriptAPI.openTimeLimit(61);
	menu.toolTip->visible = true;
	menu.npcInfoPanel->visible = true;
	const std::array<PElement, 4> passiveOverlays =
	{
		menu.messageBox,
		menu.systemNotice,
		menu.timerMenu,
		menu.npcInfoPanel
	};
	ok = checkPack(std::all_of(
			passiveOverlays.begin(),
			passiveOverlays.end(),
			[](const PElement& surface)
			{
				return surface != nullptr && surface->visible
					&& !surface->needEvents
					&& !surface->hasPointerDownInTree(TOUCH_MOUSEID)
					&& !isUIFocusElementAvailable(surface);
			}),
		resourcePack,
		"message, timer, and NPC info stay visible while remaining"
		" outside pointer and focus dispatch") && ok;
	if (Config::useQingyuUi)
	{
		auto description = std::make_shared<Goods>();
		description->intro = std::string(1600, 'A');
		menu.toolTip->setGoods(description);
		menu.toolTip->visible = true;
		auto pageLabel = menu.toolTip->getComponentByName<Label>("page");
		const auto firstPage = pageLabel ? pageLabel->getStr() : "";
		ok = checkPack(menu.toolTip->needEvents && pageLabel
			&& menu.toolTip->turnPage(UIAction::PageNext) && pageLabel->getStr() != firstPage
			&& menu.toolTip->turnPage(UIAction::PagePrevious) && pageLabel->getStr() == firstPage,
			resourcePack, "Qingyu tooltip retains its configured forward and backward pagination") && ok;
	}
	else
	{
		ok = checkPack(!menu.toolTip->needEvents && !isUIFocusElementAvailable(menu.toolTip),
			resourcePack, "original tooltip stays outside pointer and focus dispatch") && ok;
	}

	if (gameManager.global.feature.topButtonsLayout)
	{
		ok = checkPack(menu.topMenu != nullptr && menu.columnMenu != nullptr
				&& menu.columnMenu->visible
				&& !menu.columnMenu->needEvents
				&& !isUIFocusElementAvailable(menu.columnMenu)
				&& !menu.topMenu->controllerFocusCandidates().empty()
				&& menu.topMenu->activateControllerFocus(
					ControllerFocusTarget::Default),
			resourcePack,
			"top HUD keeps real focus candidates while its column overlay is"
			" non-interactive") && ok;
		menu.topMenu->deactivateControllerFocus();
		float scaleX, scaleY;
		menu.topMenu->getChildScaleFactor(scaleX, scaleY);
		for (const auto& definition : menu.topMenu->getComponentDefinitions())
		{
			if (const auto button = menu.topMenu->getComponentByName<CheckBox>(definition.name))
			{
				INIReader ini(definition.file);
				const bool stretchByDefault = !ini.HasKey("Init", "Stretch")
					&& (scaleX != 1.0f || scaleY != 1.0f);
				ok = checkPack(button->stretch == ini.GetBoolean("Init", "Stretch", stretchByDefault),
					resourcePack, "top button bitmap uses the scaled rect unless its INI sets Stretch") && ok;
			}
		}
	}
	else
	{
		ok = checkPack(menu.topMenu == nullptr && menu.columnMenu == nullptr,
			resourcePack,
			"resource profile omits the independent top and column surfaces")
			&& ok;
	}

	const MenuSurfaceCatalog::SurfacePolicy* loadingPolicy =
		MenuSurfaceCatalog::find(
			MenuSurfaceCatalog::SurfaceId::LoadingTextOverlay);
	ok = checkPack(loadingPolicy != nullptr
			&& loadingPolicy->modalKind
				== MenuSurfaceCatalog::ModalKind::Modal
			&& loadingPolicy->worldPointerPolicy
				== MenuSurfaceCatalog::WorldPointerPolicy::BlockAll
			&& loadingPolicy->worldSemanticPolicy
				== MenuSurfaceCatalog::WorldSemanticPolicy::Block
			&& loadingPolicy->focusPolicy
				== MenuSurfaceCatalog::FocusPolicy::None,
		resourcePack,
		"exclusive loading loop has an explicit modal no-focus contract")
		&& ok;

	menu.messageBox->visible = false;
	menu.systemNotice->visible = false;
	menu.timerMenu->stopTimer();
	menu.toolTip->hide();
	menu.npcInfoPanel->visible = false;
	menu.cancelControllerInteraction();
	return ok;
}

bool testSystemController(const ResourcePackExpectation& resourcePack)
{
	bool ok = true;
	System system;
	const bool complete = system.returnBtn != nullptr
		&& system.saveloadBtn != nullptr
		&& system.optionBtn != nullptr
		&& system.quitBtn != nullptr;
	if (!checkPack(complete, resourcePack,
		"system menu loads all four production actions"))
	{
		return false;
	}
	ok = checkPack(system.focusManager.getFocusedNodeId() == "return",
		resourcePack,
		"system menu keeps return as its semantic default") && ok;

	std::vector<std::pair<std::string, PElement>> visualOrder =
	{
		{ "return", system.returnBtn },
		{ "save-load", system.saveloadBtn },
		{ "options", system.optionBtn },
		{ "return-to-title", system.quitBtn }
	};
	std::stable_sort(
		visualOrder.begin(),
		visualOrder.end(),
		[](const auto& left, const auto& right)
		{
			const int leftCenter = left.second->rect.y + left.second->rect.h / 2;
			const int rightCenter = right.second->rect.y + right.second->rect.h / 2;
			return leftCenter < rightCenter;
		});
	for (std::size_t index = 0; index < visualOrder.size(); index++)
	{
		system.focusManager.focusNode(visualOrder[index].first);
		const std::string& nextId =
			visualOrder[(index + 1) % visualOrder.size()].first;
		ok = checkPack(system.handleUIAction(UIAction::NavigateDown)
			&& system.focusManager.getFocusedNodeId() == nextId,
			resourcePack,
			"system down navigation follows the resource's visual order") && ok;

		system.focusManager.focusNode(visualOrder[index].first);
		const std::string& previousId = visualOrder[
			(index + visualOrder.size() - 1) % visualOrder.size()].first;
		ok = checkPack(system.handleUIAction(UIAction::NavigateUp)
			&& system.focusManager.getFocusedNodeId() == previousId,
			resourcePack,
			"system up navigation follows the resource's visual order") && ok;
	}

	System optionFocused(true);
	ok = checkPack(optionFocused.focusManager.getFocusedNodeId() == "options",
		resourcePack,
		"system options entry explicitly requests options focus") && ok;
	System cancelSystem;
	cancelSystem.setRunning(true);
	ok = checkPack(cancelSystem.handleUIAction(UIAction::Cancel)
		&& cancelSystem.result == erOK,
		resourcePack,
		"system cancel returns to the game") && ok;
	System titleSystem;
	titleSystem.setRunning(true);
	titleSystem.focusManager.focusNode("return-to-title");
	ok = checkPack(titleSystem.handleUIAction(UIAction::Confirm)
		&& titleSystem.result == erReturnToTitle,
		resourcePack,
		"system confirms return-to-title without opening a nested menu") && ok;
	return ok;
}

bool testOptionController(
	const ResourcePackExpectation& resourcePack,
	GameManager& gameManager)
{
	bool ok = true;
	if (gameManager.controller != nullptr
		&& (gameManager.controller->joystickPanel == nullptr
			|| gameManager.controller->skillPanel == nullptr))
	{
		gameManager.controller->init();
	}
	ScopedGameInputRegistration inputRegistration(false, false);
	const bool touchControlsCreated = gameManager.controller != nullptr
		&& gameManager.controller->joystickPanel != nullptr
		&& gameManager.controller->skillPanel != nullptr;
	if (!checkPack(touchControlsCreated, resourcePack,
		"game controller creates touch controls on every platform"))
	{
		return false;
	}
#if defined(__MOBILE__)
	ok = checkPack(gameManager.controller->areTouchControlsVisible()
		&& gameManager.controller->joystickPanel->visible
		&& gameManager.controller->skillPanel->visible,
		resourcePack,
		"mobile builds show touch controls by default") && ok;
#else
	ok = checkPack(!gameManager.controller->areTouchControlsVisible()
		&& !gameManager.controller->joystickPanel->visible
		&& !gameManager.controller->skillPanel->visible,
		resourcePack,
		"desktop builds keep available touch controls hidden by default") && ok;
#endif
	const std::string previousAssetsCollectionRoot =
		File::getAssetsCollectionRoot();
	Option option;
	if (option.isMoreSettings() || option.moreSettingsButton)
	{
		bool routeOk = checkPack(option.isMoreSettings() == gameManager.global.feature.qingyuUi,
			resourcePack, "Qingyu opens full settings; original settings expose the additional entry");


		routeOk = checkPack(GamepadEssentialUITestAccess::dispatchOptionReturnClick(option, false)
			&& GamepadEssentialUITestAccess::dispatchOptionReturnClick(option, true)
			&& GamepadEssentialUITestAccess::dispatchOptionEscape(option), resourcePack,
			"managed settings retain mouse, touch and keyboard return") && routeOk;
		auto full = std::make_shared<Option>(true);
		const auto previousMode = Config::touchMoveMode;
		routeOk = checkPack(GamepadEssentialUITestAccess::clickControl(*full,
			full->getComponentByName<Button>("controlPageButton"), false) && full->getSettingsPage() == 1,
			resourcePack, "mouse switches the full settings category") && routeOk;
		routeOk = checkPack(GamepadEssentialUITestAccess::clickControl(*full,
			full->getComponentByName<Button>("walkChoice"), false) && Config::touchMoveMode == Config::TouchMoveMode::Walk,
			resourcePack, "mouse configures the finger-tap walk preference") && routeOk;
		routeOk = checkPack(GamepadEssentialUITestAccess::clickControl(*full,
			full->getComponentByName<Button>("runChoice"), true) && Config::touchMoveMode == Config::TouchMoveMode::Run,
			resourcePack, "touch configures the finger-tap run preference") && routeOk;
		Config::touchMoveMode = previousMode;
		return checkMoreSettingsController(*full) && routeOk && ok;
	}

	const bool complete = option.rtnBtn != nullptr
		&& option.music != nullptr && option.music->slideBtn != nullptr
		&& option.sound != nullptr && option.sound->slideBtn != nullptr
		&& option.speed != nullptr && option.speed->slideBtn != nullptr
		&& option.musicCB != nullptr && option.soundCB != nullptr
		&& option.speedCB != nullptr && option.playerAlpha != nullptr
		&& option.dyLoad != nullptr && (Config::useQingyuUi || option.shadow != nullptr);
	if (!checkPack(complete, resourcePack,
		"option menu loads its production controls"))
	{
		return false;
	}
	ok = checkPack(GamepadEssentialUITestAccess::dispatchOptionReturnClick(option, false),
		resourcePack, "option mouse return closes the production menu on release") && ok;
	ok = checkPack(GamepadEssentialUITestAccess::dispatchOptionReturnClick(option, true),
		resourcePack, "option touch return closes the production menu on release") && ok;
	ok = checkPack(GamepadEssentialUITestAccess::dispatchOptionEscape(option),
		resourcePack, "option Escape returns to the system menu") && ok;

	const bool slidersUsable = option.music->max > option.music->min
		&& option.sound->max > option.sound->min
		&& option.speed->max > option.speed->min
		&& option.music->slideBtn->rect.w > 0
		&& option.music->slideBtn->rect.h > 0
		&& option.sound->slideBtn->rect.w > 0
		&& option.sound->slideBtn->rect.h > 0
		&& option.speed->slideBtn->rect.w > 0
		&& option.speed->slideBtn->rect.h > 0;
	if (!checkPack(slidersUsable, resourcePack,
		"option menu loads usable production slider ranges and handles"))
	{
		return false;
	}
	int expectedMusicWidth = resourcePack.optionMusicWidth;
	if (Config::useQingyuUi)
	{
		INIReader windowDefinition("ini\\ui\\qingyu\\option\\window.ini");
		expectedMusicWidth = static_cast<int>(std::lround(static_cast<double>(expectedMusicWidth)
			* option.rect.w / windowDefinition.GetInteger("Init", "Width", 500)));
	}
	ok = checkPack(option.music->rect.w == expectedMusicWidth
		&& option.speed->max == resourcePack.optionSpeedMaximum,
		resourcePack,
		"option menu exposes resource-specific production geometry and range") && ok;

	std::vector<std::string> focusOrder = { "music", "sound", "speed" };
	const bool exposesExtendedCheckBoxes = option.playerAlpha->activated && option.dyLoad->activated;
	if (exposesExtendedCheckBoxes)
	{
		focusOrder.push_back("player-alpha");
		focusOrder.push_back("dynamic-loading");
	}
	if (!checkPack(option.touchControlsButton != nullptr
		&& option.touchControlsButton->visible
		&& option.touchControlsButton->activated,
		resourcePack,
		"option creates an enabled cross-platform touch-controls setting"))
	{
		return false;
	}
	focusOrder.push_back("touch-controls");
	if (!checkPack(option.cheatSettingsButton != nullptr
		&& option.cheatSettingsButton->visible
		&& option.cheatSettingsButton->activated
		&& option.cheatSettingsButton->rect.y
			== option.touchControlsButton->rect.y,
		resourcePack,
		"option creates a touch-accessible cheat setting beside touch controls"))
	{
		return false;
	}
	focusOrder.push_back("cheat-settings");
	if (!checkPack(option.experienceMultiplierButton != nullptr
		&& option.experienceMultiplierButton->visible
		&& option.experienceMultiplierButton->activated,
		resourcePack, "option exposes the player experience multiplier"))
	{
		return false;
	}
	focusOrder.push_back("experience-multiplier");
	if (option.themeButton != nullptr)
	{
		focusOrder.push_back("ui-theme");
	}

	if (option.automaticSaveButton) focusOrder.push_back("automatic-save");
	ok = checkPack(option.focusManager.getFocusedNodeId() == "music",
		resourcePack,
		"option defaults to the first usable production slider") && ok;
	for (std::size_t index = 1; index <= focusOrder.size(); index++)
	{
		ok = checkPack(option.handleUIAction(UIAction::NavigateDown)
			&& option.focusManager.getFocusedNodeId()
				== focusOrder[index % focusOrder.size()],
			resourcePack,
			"option follows and wraps its enabled vertical setting order") && ok;
	}
	ok = checkPack(option.handleUIAction(UIAction::NavigateUp)
		&& option.focusManager.getFocusedNodeId() == focusOrder.back(),
		resourcePack,
		"option wraps upward to the last enabled setting") && ok;
	ok = checkPack(!option.focusManager.focusNode("shadow"),
		resourcePack,
		"option omits the production-disabled shadow setting from focus") && ok;
	if (exposesExtendedCheckBoxes)
	{
		ok = checkPack(option.focusManager.focusNode("player-alpha")
			&& option.focusManager.focusNode("dynamic-loading"),
			resourcePack,
			"option exposes the resource's enabled checkbox settings") && ok;
	}
	else
	{
		ok = checkPack(!option.playerAlpha->activated
			&& !option.dyLoad->activated
			&& !option.focusManager.focusNode("player-alpha")
			&& !option.focusManager.focusNode("dynamic-loading"),
			resourcePack,
			"option skips checkbox settings without a drawable control or label") && ok;
	}
	option.focusManager.focusDefault();

	const int previousExperienceMultiplier = Config::experienceMultiplier;
	int expectedExperienceMultiplier = previousExperienceMultiplier;
	for (int step = 0; step < 3; ++step)
	{
		expectedExperienceMultiplier = expectedExperienceMultiplier % 3 + 1;
		ok = checkPack(option.focusManager.focusNode("experience-multiplier")
			&& option.handleUIAction(UIAction::Confirm)
			&& Config::experienceMultiplier == expectedExperienceMultiplier,
			resourcePack, "confirm cycles experience through one, two and three times") && ok;
		Config::load();
		ok = checkPack(Config::experienceMultiplier == expectedExperienceMultiplier,
			resourcePack, "experience selection persists in application settings") && ok;
	}
	Config::experienceMultiplier = previousExperienceMultiplier;
	Config::save();
	option.focusManager.focusDefault();

	if (gameManager.global.feature.automaticSave)
	{
		const bool previousAutomaticSave = Config::automaticSaveEnabled;
		ok = checkPack(option.automaticSaveButton && option.focusManager.focusNode("automatic-save")
			&& option.handleUIAction(UIAction::Confirm) && Config::automaticSaveEnabled != previousAutomaticSave,
			resourcePack, "Qingyu exposes its independent automatic save option") && ok;
		Config::load();
		ok = checkPack(Config::automaticSaveEnabled != previousAutomaticSave,
			resourcePack, "automatic save switch persists in shared application settings") && ok;
		option.handleUIAction(UIAction::Confirm);
		option.focusManager.focusDefault();
	}
	else
	{
		ok = checkPack(!option.automaticSaveButton, resourcePack, "original options retain their existing controls") && ok;
	}

	const bool touchControlsVisibleBefore =
		gameManager.controller->areTouchControlsVisible();
	const bool touchControlsFocused =
		option.focusManager.focusNode("touch-controls");
	const bool firstTouchToggleHandled =
		touchControlsFocused
		&& option.handleUIAction(UIAction::Confirm);
	const bool firstTouchToggleDeferred =
		gameManager.controller->areTouchControlsVisible()
			== touchControlsVisibleBefore
		&& !Element::isRawPointerInputBlocked();
	Element::dispatchFrameGlobalInput(Engine::getInstance());
	const bool touchControlsToggled =
		gameManager.controller->areTouchControlsVisible()
			!= touchControlsVisibleBefore
		&& Element::isRawPointerInputBlocked();
	Element::dispatchFrameGlobalInput(Engine::getInstance());
	const bool firstTouchToggleGateDrained =
		!Element::isRawPointerInputBlocked();
	const bool secondTouchToggleHandled =
		firstTouchToggleHandled
		&& option.handleUIAction(UIAction::Confirm);
	const bool secondTouchToggleDeferred =
		gameManager.controller->areTouchControlsVisible()
			!= touchControlsVisibleBefore
		&& !Element::isRawPointerInputBlocked();
	Element::dispatchFrameGlobalInput(Engine::getInstance());
	const bool touchControlsRestored =
		gameManager.controller->areTouchControlsVisible()
			== touchControlsVisibleBefore
		&& Element::isRawPointerInputBlocked();
	Element::dispatchFrameGlobalInput(Engine::getInstance());
	const bool secondTouchToggleGateDrained =
		!Element::isRawPointerInputBlocked();
	ok = checkPack(touchControlsFocused
		&& firstTouchToggleHandled
		&& firstTouchToggleDeferred
		&& touchControlsToggled
		&& firstTouchToggleGateDrained
		&& secondTouchToggleHandled
		&& secondTouchToggleDeferred
		&& touchControlsRestored
		&& secondTouchToggleGateDrained,
		resourcePack,
		"option confirmation toggles and restores cross-platform touch controls through the pre-pointer transaction") && ok;
	option.focusManager.focusDefault();

	const bool cheatPanelOpened =
		option.focusManager.focusNode("cheat-settings")
		&& option.handleUIAction(UIAction::Confirm)
		&& option.focusManager.getFocusedNodeId() == "cheat-mode"
		&& !option.music->visible
		&& !option.focusManager.focusNode("music");
	if (cheatPanelOpened)
	{
		gameManager.setCheatModeEnabled(false);
		ok = checkPack(option.focusManager.focusNode("run-without-thew-cost")
			&& option.handleUIAction(UIAction::Confirm)
			&& !gameManager.isCheatRunWithoutThewCostEnabled(), resourcePack,
			"run-only option requires cheat mode") && ok;
		ok = checkPack(option.focusManager.focusNode("cheat-mode") && option.handleUIAction(UIAction::Confirm)
			&& option.focusManager.focusNode("run-without-thew-cost") && option.handleUIAction(UIAction::Confirm)
			&& gameManager.isCheatRunWithoutThewCostEnabled() && !gameManager.isCheatInvincibilityEnabled(), resourcePack,
			"controller confirmation enables independent run stamina exemption") && ok;
		auto runButton = option.focusManager.getFocusedElement();
		for (const bool touch : { false, true })
		{
			ok = checkPack(GamepadEssentialUITestAccess::clickControl(option, runButton, touch)
				&& !gameManager.isCheatRunWithoutThewCostEnabled()
				&& GamepadEssentialUITestAccess::clickControl(option, runButton, touch)
				&& gameManager.isCheatRunWithoutThewCostEnabled(), resourcePack,
				"mouse and touch toggle the same run-only option exactly once on release") && ok;
		}
		int previousBottom = option.rect.y;
		for (const char* id : { "cheat-mode", "invincibility", "run-without-thew-cost", "restore-resources",
			"increase-magic-level", "increase-player-level", "add-money", "cheat-back" })
		{
			ok = checkPack(option.focusManager.focusNode(id), resourcePack, "every cheat action remains reachable") && ok;
			const auto control = option.focusManager.getFocusedElement();
			if (!control) continue;
			const Rect bounds = control->rect;
			ok = checkPack(bounds.y >= previousBottom && bounds.h > 0 && bounds.x >= option.rect.x
				&& bounds.x + bounds.w <= option.rect.x + option.rect.w
				&& bounds.y + bounds.h <= option.rect.y + option.rect.h, resourcePack,
				"expanded cheat actions fit their production panel without covering each other or the return button") && ok;
			previousBottom = bounds.y + bounds.h;
		}
		ok = checkPack(option.focusManager.focusNode("cheat-mode") && option.handleUIAction(UIAction::Confirm)
			&& !gameManager.isCheatRunWithoutThewCostEnabled(), resourcePack,
			"turning off cheat mode clears the independent run option") && ok;
	}
	const bool cheatPanelClosed = cheatPanelOpened
		&& option.handleUIAction(UIAction::Cancel)
		&& option.focusManager.getFocusedNodeId() == "cheat-settings"
		&& option.music->visible;
	ok = checkPack(cheatPanelOpened && cheatPanelClosed,
		resourcePack,
		"option cheat panel opens as an independent focus scope and returns to its entry") && ok;
	option.focusManager.focusDefault();

	const float originalMusicVolume = Config::getMusicVolume();
	const float originalSoundVolume = Config::getSoundVolume();
	const float originalGameSpeed = Config::getGameSpeed();
	const bool originalPlayerAlpha = Config::playerAlpha;
	const bool originalDynamicLoading = Config::loadAsync;
	const std::filesystem::path temporaryRoot =
		makeUniqueTestDirectory("jxqy_gamepad_option_test");
	std::error_code errorCode;
	std::filesystem::remove_all(temporaryRoot, errorCode);
	errorCode.clear();
	std::filesystem::create_directories(temporaryRoot, errorCode);
	if (!checkPack(!errorCode, resourcePack,
		"option test creates an isolated configuration directory"))
	{
		return false;
	}
	const std::filesystem::path temporaryAssetsRoot =
		temporaryRoot / "assets";
	std::filesystem::create_directories(
		temporaryAssetsRoot, errorCode);
	File::setAssetsCollectionRoot(
		temporaryAssetsRoot.generic_string());

	auto testSlider = [&](const std::string& focusId,
		const std::shared_ptr<Scrollbar>& scrollbar,
		const std::function<float()>& currentValue,
		const std::function<float(const Scrollbar&)>& expectedValue,
		const std::string& label)
	{
		const int step = scrollbar->lineSize > 0 ? scrollbar->lineSize : 1;
		const int middle = scrollbar->min
			+ (scrollbar->max - scrollbar->min) / 2;
		scrollbar->setPosition(middle);
		const int expectedRight = std::min(scrollbar->max, middle + step);
		bool sliderOk = option.focusManager.focusNode(focusId)
			&& option.handleUIAction(UIAction::NavigateRight)
			&& scrollbar->position == expectedRight
			&& nearlyEqual(currentValue(), expectedValue(*scrollbar));
		sliderOk = option.handleUIAction(UIAction::NavigateLeft)
			&& scrollbar->position == middle
			&& nearlyEqual(currentValue(), expectedValue(*scrollbar))
			&& sliderOk;
		ok = checkPack(sliderOk, resourcePack,
			"option adjusts and applies the " + label
				+ " slider with left and right") && ok;
	};

	testSlider(
		"music",
		option.music,
		[]() { return Config::getMusicVolume(); },
		[](const Scrollbar& scrollbar)
		{
			return expectedScrollbarVolume(scrollbar);
		},
		"music volume");
	testSlider(
		"sound",
		option.sound,
		[]() { return Config::getSoundVolume(); },
		[](const Scrollbar& scrollbar)
		{
			return expectedScrollbarVolume(scrollbar);
		},
		"sound volume");
	testSlider(
		"speed",
		option.speed,
		[]() { return Config::getGameSpeed(); },
		[](const Scrollbar& scrollbar)
		{
			return expectedSpeedAtPosition(scrollbar);
		},
		"game speed");

	option.focusManager.focusNode("music");
	option.musicCB->checked = false;
	ok = checkPack(option.handleUIAction(UIAction::Confirm)
		&& option.musicCB->checked
		&& option.music->position == option.music->min
		&& nearlyEqual(Config::getMusicVolume(), 0.0f)
		&& option.handleUIAction(UIAction::Confirm)
		&& !option.musicCB->checked
		&& option.music->position == option.music->max
		&& nearlyEqual(Config::getMusicVolume(), 1.0f),
		resourcePack,
		"option confirmation toggles production music mute") && ok;

	option.focusManager.focusNode("sound");
	option.soundCB->checked = false;
	ok = checkPack(option.handleUIAction(UIAction::Confirm)
		&& option.soundCB->checked
		&& option.sound->position == option.sound->min
		&& nearlyEqual(Config::getSoundVolume(), 0.0f)
		&& option.handleUIAction(UIAction::Confirm)
		&& !option.soundCB->checked
		&& option.sound->position == option.sound->max
		&& nearlyEqual(Config::getSoundVolume(), 1.0f),
		resourcePack,
		"option confirmation toggles production sound mute") && ok;

	option.speed->setPosition(option.speed->min);
	const int defaultSpeedPosition = expectedDefaultSpeedPosition(*option.speed);
	ok = checkPack(option.focusManager.focusNode("speed")
		&& option.handleUIAction(UIAction::Confirm)
		&& option.speed->position == defaultSpeedPosition
		&& nearlyEqual(
			Config::getGameSpeed(), expectedSpeedAtPosition(*option.speed)),
		resourcePack,
		"option confirmation resets production game speed") && ok;

	if (exposesExtendedCheckBoxes)
	{
		const bool playerAlphaBefore = Config::playerAlpha;
		const bool playerAlphaCheckedBefore = option.playerAlpha->checked;
		ok = checkPack(option.focusManager.focusNode("player-alpha")
			&& option.handleUIAction(UIAction::Confirm)
			&& option.playerAlpha->checked != playerAlphaCheckedBefore
			&& Config::playerAlpha != playerAlphaBefore
			&& Config::playerAlpha == !option.playerAlpha->checked,
			resourcePack,
			"option confirmation applies the player-alpha checkbox") && ok;

		const bool dynamicLoadingBefore = Config::loadAsync;
		const bool dynamicLoadingCheckedBefore = option.dyLoad->checked;
		ok = checkPack(option.focusManager.focusNode("dynamic-loading")
			&& option.handleUIAction(UIAction::Confirm)
			&& option.dyLoad->checked != dynamicLoadingCheckedBefore
			&& Config::loadAsync != dynamicLoadingBefore
			&& Config::loadAsync == !option.dyLoad->checked,
			resourcePack,
			"option confirmation applies the dynamic-loading checkbox") && ok;
	}

	option.setRunning(true);
	ok = checkPack(option.handleUIAction(UIAction::Cancel)
		&& option.result == erOK,
		resourcePack,
		"option cancel returns to the system menu") && ok;

	Config::setMusicVolume(originalMusicVolume);
	Config::setSoundVolume(originalSoundVolume);
	Config::setGameSpeed(originalGameSpeed);
	Config::playerAlpha = originalPlayerAlpha;
	Config::loadAsync = originalDynamicLoading;
	File::setAssetsCollectionRoot(previousAssetsCollectionRoot);
	std::filesystem::remove_all(temporaryRoot, errorCode);
	return ok;
}

bool testSaveLoadController(
	const ResourcePackExpectation& resourcePack,
	ResourceManager& resourceManager,
	GameManager& gameManager)
{
	bool ok = true;
	SaveLoad combined(true, true);
	SaveLoad loadOnly(false, true);
	SaveLoad saveOnly(true, false);
	const bool complete = combined.listBox != nullptr
		&& combined.loadBtn != nullptr
		&& combined.saveBtn != nullptr
		&& combined.exitBtn != nullptr
		&& loadOnly.listBox != nullptr
		&& loadOnly.loadBtn != nullptr
		&& loadOnly.exitBtn != nullptr
		&& saveOnly.listBox != nullptr
		&& saveOnly.saveBtn != nullptr
		&& saveOnly.exitBtn != nullptr;
	if (!checkPack(complete, resourcePack,
		"save-load menu loads its production controls"))
	{
		return false;
	}
	ok = checkPack(
		static_cast<int>(combined.listBox->itemButton.size())
			== resourcePack.saveSlotCount,
		resourcePack,
		"save-load exposes the resource's configured slot count") && ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
			== combined.loadBtn
		&& combined.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
			== combined.saveBtn
		&& combined.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
			== combined.exitBtn
		&& combined.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
			== combined.loadBtn
		&& combined.handleUIAction(UIAction::NavigateLeft)
		&& GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
			== combined.exitBtn,
		resourcePack,
		"save-load cycles load, save, and return as horizontal actions") && ok;

	const std::filesystem::path temporaryRoot =
		makeUniqueTestDirectory("jxqy_gamepad_save_load_test");
	std::error_code errorCode;
	std::filesystem::remove_all(temporaryRoot, errorCode);
	std::filesystem::create_directories(temporaryRoot, errorCode);
	File::setActiveResourceRoot(temporaryRoot.generic_string());
	File::setCommonResourceRoot("");
	File::setResourceFallbackRoots({});
	File::setUiResourceFallbackRoots({});
	// The unique directory already separates every pack/theme invocation.
	File::setActiveSaveNamespace(temporaryRoot.filename().string());

	if (GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
		!= combined.loadBtn)
	{
		combined.handleUIAction(UIAction::NavigateRight);
	}
	combined.index = 0;
	combined.listBox->setSelectedIndex(0);
	ok = checkPack(combined.handleUIAction(UIAction::NavigateUp)
		&& combined.index == resourcePack.saveSlotCount - 1
		&& combined.handleUIAction(UIAction::NavigateDown)
		&& combined.index == 0,
		resourcePack,
		"save-load wraps through real save slots") && ok;

	loadOnly.setRunning(true);
	ok = checkPack(
		GamepadEssentialUITestAccess::focusedSaveLoadControl(loadOnly)
			== loadOnly.loadBtn
		&& !loadOnly.saveBtn->visible
		&& loadOnly.handleUIAction(UIAction::Confirm)
		&& loadOnly.result == erNone,
		resourcePack,
		"load-only mode rejects confirmation before a slot is selected") && ok;
#if !defined(__ANDROID__) && !defined(__APPLE__)
	loadOnly.index = 0;
	loadOnly.listBox->setSelectedIndex(0);
	ok = checkPack(loadOnly.handleUIAction(UIAction::Confirm)
		&& loadOnly.result == erNone,
		resourcePack,
		"load-only mode rejects an empty temporary slot") && ok;
	ok = checkPack(writeSaveMarker(1),
		resourcePack,
		"load-only test creates an isolated save marker") && ok;
	ok = checkPack(loadOnly.handleUIAction(UIAction::Confirm)
		&& loadOnly.result == erLoad,
		resourcePack,
		"load-only mode accepts an existing isolated slot") && ok;
#endif

	saveOnly.index = 0;
	saveOnly.listBox->setSelectedIndex(0);
	saveOnly.setRunning(true);
	gameManager.inEvent = true;
	ok = checkPack(
		GamepadEssentialUITestAccess::focusedSaveLoadControl(saveOnly)
			== saveOnly.saveBtn
		&& !saveOnly.loadBtn->visible
		&& saveOnly.handleUIAction(UIAction::Confirm)
		&& saveOnly.result == erNone,
		resourcePack,
		"save-only mode keeps the event save gate") && ok;
	gameManager.inEvent = false;
	gameManager.global.data.saveDisabled = true;
	ok = checkPack(saveOnly.handleUIAction(UIAction::Confirm)
		&& saveOnly.result == erNone,
		resourcePack,
		"save-only mode keeps the location save gate") && ok;
	gameManager.global.data.saveDisabled = false;
	ok = checkPack(saveOnly.handleUIAction(UIAction::Confirm)
		&& saveOnly.result == erSave,
		resourcePack,
		"save-only mode returns a save request without writing the save") && ok;

	for (int slot : { 8, 9 })
	{
		if (slot > resourcePack.saveSlotCount) continue;
		saveOnly.result = erNone;
		saveOnly.index = slot - 2;
		saveOnly.listBox->setSelectedIndex(slot - 2);
		ok = checkPack(saveOnly.handleUIAction(UIAction::NavigateDown)
			&& saveOnly.index == slot - 1 && saveOnly.handleUIAction(UIAction::Confirm)
			&& saveOnly.result == erSave, resourcePack, "manual eight and nine are selectable save actions") && ok;
	}
	if (resourcePack.saveSlotCount == SaveSlots::Automatic)
	{
		saveOnly.result = erNone;
		saveOnly.handleUIAction(UIAction::NavigateDown);
		ok = checkPack(saveOnly.index == 9 && !saveOnly.saveBtn->activated,
			resourcePack, "automatic slot disables manual saving and leaves return available") && ok;
		loadOnly.result = erNone;
		loadOnly.index = 8;
		loadOnly.listBox->setSelectedIndex(8);
		const std::string automaticMarker = "[State]\nMap=auto.map\n";
		const bool automaticMarkerWritten = File::writeFileChecked(
			"save/rpg_auto/game.ini", automaticMarker.data(),
			static_cast<int>(automaticMarker.size()));
		std::unique_ptr<char[]> automaticMarkerData;
		int automaticMarkerLength = 0;
		const bool automaticMarkerRead = File::readFile("save/rpg_auto/game.ini",
			automaticMarkerData, automaticMarkerLength);
		std::cerr << "automatic marker: " << resourcePack.id
			<< " path=" << File::getAssetsName("save/rpg_auto/game.ini")
			<< " written=" << automaticMarkerWritten
			<< " exists=" << File::fileExist("save/rpg_auto/game.ini")
			<< " bytes=" << automaticMarkerLength << std::endl;
		ok = checkPack(automaticMarkerWritten && automaticMarkerRead
			&& automaticMarkerData != nullptr
			&& std::string(automaticMarkerData.get(), automaticMarkerLength) == automaticMarker,
			resourcePack, "automatic directory fixture is written and readable before navigation") && ok;
		ok = checkPack(loadOnly.handleUIAction(UIAction::NavigateDown) && loadOnly.index == 9
			&& loadOnly.handleUIAction(UIAction::Confirm) && loadOnly.result == erLoad,
			resourcePack, "title-style load-only UI can read the existing automatic directory") && ok;
	}

	if (GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
		!= combined.exitBtn)
	{
		combined.handleUIAction(UIAction::NavigateLeft);
	}
	combined.result = erNone;
	combined.setRunning(true);
	ok = checkPack(
		GamepadEssentialUITestAccess::focusedSaveLoadControl(combined)
			== combined.exitBtn
		&& combined.handleUIAction(UIAction::Confirm)
		&& combined.result == erOK,
		resourcePack,
		"save-load confirms its focused return button") && ok;
	combined.result = erNone;
	combined.setRunning(true);
	ok = checkPack(combined.handleUIAction(UIAction::Cancel)
		&& combined.result == erOK,
		resourcePack,
		"save-load cancel returns without selecting an action") && ok;

	ok = checkPack(resourceManager.setActiveResourcePackById(resourcePack.id),
		resourcePack,
		"save-load test restores the production resource roots") && ok;
	std::filesystem::remove_all(temporaryRoot, errorCode);
	return ok;
}

bool testSaveOptionsRendering(const ResourcePackExpectation& pack, const std::filesystem::path& assetsRoot)
{
	Engine* engine = Engine::getInstance();
	VirtualGamepadTest::SDLSession sdlSession;
	VirtualGamepadTest::VirtualGamepad gamepad("JXQY Experience Option Pad");
	auto& input = const_cast<GameInput::PhysicalInputManager&>(engine->inputActions());
	HeadlessPhysicalInputTest::ScopedPhysicalInputManager inputScope(input);
	const bool initializeTtf = TTF_WasInit() == 0;
	if (!check(inputScope.isInitialized() && (!initializeTtf || TTF_Init()), "initialize save menu renderer and input")) return false;
	int oldWidth = 0, oldHeight = 0;
	engine->getWindowSize(oldWidth, oldHeight);
	engine->setFontName((assetsRoot / "engine/font/font.ttf").string());
	bool ok = true;
	for (const Point size : { Point{640, 480}, Point{800, 600}, Point{960, 540} })
	{
		BaseComponent resourceCache;
		resourceCache.tryCleanRes();
		auto surface = make_shared_surface(SDL_CreateSurface(size.x, size.y, SDL_PIXELFORMAT_ARGB8888));
		auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
		if (!check(renderer != nullptr, "create save menu software renderer")) return false;
		auto* previousRenderer = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
		GamepadEssentialUITestAccess::setLogicalSize(size.x, size.y);
		{
			const auto capture = [&](const std::shared_ptr<Element>& menu, const std::string& label)
			{
				HeadlessPhysicalInputTest::ScopedRunningOwner owner(menu);
				menu->visible = true;
				engine->renderClear(24, 32, 38, 255);
				menu->drawAll();
				if (const char* directory = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"))
				{
					std::filesystem::create_directories(std::filesystem::u8path(directory));
					const auto path = std::filesystem::u8path(directory) / (std::string(pack.id) +
						(Config::useQingyuUi ? "-qingyu-" : "-original-") + label + "-" +
						std::to_string(size.x) + "x" + std::to_string(size.y) + ".png");
					auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
					ok = check(pixels && IMG_SavePNG(pixels.get(), path.string().c_str()), "capture save/options layout") && ok;
				}
			};
			auto option = std::make_shared<Option>(true);
			ok = checkMoreSettingsController(*option) && ok;
			for (int page = 0; page < 3; ++page)
			{
				option->selectSettingsPage(page);
				capture(option, "full-settings-" + std::to_string(page));
			}

			auto saves = std::make_shared<SaveLoad>(true, true);
			GamepadEssentialUITestAccess::selectSaveSlot(*saves, 0);
			capture(saves, "save-first");
			for (bool touch : {false, true})
			{
				const int manualIndex = std::min(pack.saveSlotCount, SaveSlots::ManualCount) - 1;
				ok = checkPack(GamepadEssentialUITestAccess::clickControl(*saves, saves->listBox->itemButton[manualIndex], touch)
					&& saves->index == manualIndex && saves->saveBtn->activated,
					pack, "mouse and touch can save the final manual slot") && ok;
				if (pack.saveSlotCount == SaveSlots::Automatic)
				{
					ok = checkPack(GamepadEssentialUITestAccess::clickControl(*saves, saves->listBox->itemButton[9], touch)
						&& saves->index == 9 && !saves->saveBtn->activated && !saves->saveBtn->visible,
						pack, "mouse and touch select automatic without a manual-save action") && ok;
				}
			}
			capture(saves, pack.saveSlotCount == SaveSlots::Automatic ? "save-auto" : "save-last");
		}
		resourceCache.tryCleanRes();
		GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer);
		SDL_DestroyRenderer(renderer);
	}
	GamepadEssentialUITestAccess::setLogicalSize(oldWidth, oldHeight);
	engine->setFontName("");
	if (initializeTtf) TTF_Quit();
	return ok;
}

bool testYesNoAndDialogController(const ResourcePackExpectation& resourcePack)
{
	bool ok = true;
	const bool qingyu = Config::useQingyuUi;
	INIReader dialogLabelDefinition(qingyu ? "ini\\ui\\qingyu\\dialog\\label.ini" : "ini\\ui\\dialog\\label.ini");
	ok = checkPack(dialogLabelDefinition.ParseError() == 0
		&& (qingyu || dialogLabelDefinition.GetInteger("Init", "LineCount", 0)
			== resourcePack.dialogLineCount),
		resourcePack,
		"dialog production resource declares its explicit row count") && ok;
	if (!qingyu && std::string(resourcePack.id) == "YYCS")
	{
		ok = checkPack(
			dialogLabelDefinition.GetInteger("Init", "Font", 0) == 18 &&
			dialogLabelDefinition.GetInteger(
				"Init", "CharactersPerLine", 0) == 17 &&
			dialogLabelDefinition.GetInteger("Init", "LineHeight", 0) == 22,
			resourcePack,
			"dialog production resource declares the enlarged non-overlapping text grid") && ok;
	}
	YesNo yesNo("Controller confirmation");
	if (!checkPack(yesNo.yes != nullptr && yesNo.no != nullptr
		&& yesNo.label != nullptr,
		resourcePack,
		"yes-no loads its production controls"))
	{
		return false;
	}
	const int yesCenterX = yesNo.yes->rect.x + yesNo.yes->rect.w / 2;
	const int yesCenterY = yesNo.yes->rect.y + yesNo.yes->rect.h / 2;
	const int noCenterX = yesNo.no->rect.x + yesNo.no->rect.w / 2;
	const int noCenterY = yesNo.no->rect.y + yesNo.no->rect.h / 2;
	const int deltaX = yesCenterX - noCenterX;
	const int deltaY = yesCenterY - noCenterY;
	const UIAction navigateToYes =
		std::abs(deltaX) >= std::abs(deltaY)
			? (deltaX < 0
				? UIAction::NavigateLeft : UIAction::NavigateRight)
			: (deltaY < 0
				? UIAction::NavigateUp : UIAction::NavigateDown);
	ok = checkPack(deltaX != 0 || deltaY != 0,
		resourcePack,
		"yes-no production controls have distinct visual positions") && ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::focusedYesNoControl(yesNo) == yesNo.no
		&& yesNo.handleUIAction(navigateToYes)
		&& GamepadEssentialUITestAccess::focusedYesNoControl(yesNo)
			== yesNo.yes,
		resourcePack,
		"yes-no defaults to no and navigates toward the visually positioned yes button") && ok;
	yesNo.setRunning(true);
	ok = checkPack(yesNo.handleUIAction(UIAction::Confirm)
		&& yesNo.result == erOK,
		resourcePack,
		"yes-no confirms the focused affirmative action") && ok;
	YesNo cancelYesNo("Controller cancellation");
	cancelYesNo.setRunning(true);
	ok = checkPack(cancelYesNo.handleUIAction(UIAction::Cancel)
		&& cancelYesNo.result == erExit,
		resourcePack,
		"yes-no maps cancel to the negative action") && ok;

	Dialog dialog;
	auto dialogLabel = dialog.getComponentByName<TalkLabel>("label");
	if (!checkPack(dialogLabel != nullptr && dialogLabel->fontSize > 0,
		resourcePack,
		"dialog loads its production talk label"))
	{
		return false;
	}
	const int dialogCharactersPerLine = dialogLabelDefinition.GetInteger("Init", "CharactersPerLine",
		std::max(1, dialogLabel->rect.w / dialogLabel->fontSize));
	const int lineCount = qingyu ? std::max(1, dialogLabel->rect.h / dialogLabel->fontSize) : resourcePack.dialogLineCount;
	const int expectedDialogPageCharacters =
		dialogCharactersPerLine * lineCount;
	const int productionDialogHeight = dialogLabel->rect.h;
	if (!qingyu) dialogLabel->rect.h = dialogLabel->fontSize;
	const std::vector<TalkString> productionDialogPages =
		dialogLabel->splitTalkString(std::string(
			static_cast<std::size_t>(expectedDialogPageCharacters + 1), 'D'));
	dialogLabel->rect.h = productionDialogHeight;
	ok = checkPack(productionDialogPages.size() == 2
		&& static_cast<int>(productionDialogPages.front().talkChar.size())
			== expectedDialogPageCharacters,
		resourcePack,
		"dialog pagination keeps the production resource's explicit row count"
			+ std::string(" (expected first page ")
			+ std::to_string(expectedDialogPageCharacters)
			+ ", actual "
			+ std::to_string(productionDialogPages.empty()
				? 0 : productionDialogPages.front().talkChar.size())
			+ ", pages " + std::to_string(productionDialogPages.size()) + ")") && ok;

	if (!qingyu && std::string(resourcePack.id) == "YYCS")
	{
		const std::vector<TalkString> exactPage =
			dialogLabel->splitTalkString(std::string(51, 'D'));
		const std::vector<TalkString> overflowPage =
			dialogLabel->splitTalkString(std::string(52, 'D'));
		const std::vector<TalkString> explicitRows =
			dialogLabel->splitTalkString(
				u8"甲\n\n<color=red>乙\r\n丙");
		ok = checkPack(
			exactPage.size() == 1 && exactPage[0].talkChar.size() == 51 &&
			overflowPage.size() == 2 &&
			overflowPage[0].talkChar.size() == 51 &&
			overflowPage[1].talkChar.size() == 1,
			resourcePack,
			"dialog exact 51-character pages do not append an empty page") && ok;
		ok = checkPack(
			explicitRows.size() == 2 &&
			explicitRows[0].talkChar.size() == 2 &&
			explicitRows[0].talkChar[0].row == 0 &&
			explicitRows[0].talkChar[1].row == 2 &&
			explicitRows[0].talkChar[1].color == 0xFFFF0000 &&
			explicitRows[1].talkChar.size() == 1 &&
			explicitRows[1].talkChar[0].color == 0xFFFF0000,
			resourcePack,
			"dialog literal line breaks preserve blank rows and color across page boundaries") && ok;

		const unsigned int originalColor = dialogLabel->color;
		dialogLabel->color = 0x80102030;
		const std::vector<TalkString> rangedColors =
			dialogLabel->splitTalkString(
				u8"<color=1,2,3,64><color=BeginRangeDefault>甲"
				u8"<color=Red>乙<color=Default>丙<enter>"
				u8"<color=4,5,6>丁<color=EndRangeDefault>戊"
				u8"<color=Default>己<color=Black>庚<color=Unknown>辛");
		dialogLabel->color = originalColor;
		ok = checkPack(
			rangedColors.size() == 2 &&
			rangedColors[0].talkChar.size() == 3 &&
			rangedColors[0].talkChar[0].color == 0x40010203 &&
			rangedColors[0].talkChar[1].color == 0x40FF0000 &&
			rangedColors[0].talkChar[2].color == 0x40010203 &&
			rangedColors[1].talkChar.size() == 5 &&
			rangedColors[1].talkChar[0].color == 0x40040506 &&
			rangedColors[1].talkChar[1].color == 0x40040506 &&
			rangedColors[1].talkChar[2].color == 0x80102030 &&
			rangedColors[1].talkChar[3].color == 0x80000000 &&
			rangedColors[1].talkChar[4].color == 0x80000000,
			resourcePack,
			"dialog color ranges preserve contextual defaults and alpha across pages"
			" without rendering markup or resetting color on range end") && ok;
	}

	{
		const auto markedPages = dialogLabel->splitTalkString(
			u8"甲<Enter><color=Red>乙<enter>丙\n丁\r\n戊\r己");
		// Qingyu's fitted panel can hold fewer rows in a small window.
		const std::array<const char*, 6> expectedCharacters = { u8"甲", u8"乙", u8"丙", u8"丁", u8"戊", u8"己" };
		bool markedPagesMatch = markedPages.size() == static_cast<std::size_t>(2 + (4 + lineCount - 1) / lineCount);
		std::size_t characterIndex = 0;
		for (std::size_t page = 0; page < markedPages.size(); ++page)
		{
			const int expectedCount = page < 2 ? 1 : std::min(lineCount, 4 - static_cast<int>(page - 2) * lineCount);
			markedPagesMatch = markedPagesMatch && static_cast<int>(markedPages[page].talkChar.size()) == expectedCount;
			for (std::size_t row = 0; row < markedPages[page].talkChar.size(); ++row, ++characterIndex)
			{
				const auto& character = markedPages[page].talkChar[row];
				markedPagesMatch = markedPagesMatch && characterIndex < expectedCharacters.size() &&
					character.s == expectedCharacters[characterIndex] && character.row == static_cast<int>(row) &&
					character.column == 0 && character.color == (page == 0 ? dialogLabel->color : 0xFFFF0000);
			}
		}
		ok = checkPack(markedPagesMatch && characterIndex == expectedCharacters.size(),
			resourcePack,
			"dialog Enter markers force pages while LF, CRLF, and CR retain line breaks and color") && ok;
		const std::string fullPage(expectedDialogPageCharacters, 'D');
		const auto boundaryPages = dialogLabel->splitTalkString(fullPage + u8"<enter>乙<Enter>");
		ok = checkPack(boundaryPages.size() == 2
			&& boundaryPages[0].talkChar.size() == fullPage.size()
			&& boundaryPages[1].talkChar.size() == 1
			&& boundaryPages[1].talkChar[0].s == u8"乙",
			resourcePack,
			"forced breaks at a full page and at the end do not append blank pages") && ok;
		dialog.setTalkStr(u8"甲<Enter>乙");
		dialog.setRunning(true);
		ok = checkPack(dialog.handleUIAction(UIAction::Confirm) && dialog.result == erNone
			&& dialogLabel->isPageComplete(), resourcePack,
			"first confirmation reveals only the current forced page") && ok;
		ok = checkPack(dialog.handleUIAction(UIAction::Confirm) && dialog.result == erNone
			&& !dialogLabel->isPageComplete(), resourcePack,
			"second confirmation opens the next forced page instead of closing dialogue") && ok;
		ok = checkPack(dialog.handleUIAction(UIAction::Confirm) && dialog.result == erNone
			&& dialogLabel->isPageComplete()
			&& dialog.handleUIAction(UIAction::Confirm) && dialog.result == erOK,
			resourcePack, "last forced page must be revealed and confirmed before dialogue closes") && ok;
		dialog.result = erNone;
	}
	if (std::string(resourcePack.id) == "JXQY2")
	{
		TalkLabel defaultDialogLabel;
		const std::vector<TalkString> defaultDialogPages =
			defaultDialogLabel.splitTalkString(std::string(19 * 3 + 1, 'D'));
		ok = checkPack(defaultDialogPages.size() == 2
			&& defaultDialogPages.front().talkChar.size() == 19 * 3,
			resourcePack,
			"dialog fallback keeps the JXQY2 three-line default") && ok;

		TalkLabel legacyGeometryDialogLabel;
		legacyGeometryDialogLabel.rect.w = 456;
		legacyGeometryDialogLabel.rect.h = 54;
		legacyGeometryDialogLabel.fontSize = 16;
		const std::vector<TalkString> legacyGeometryDialogPages =
			legacyGeometryDialogLabel.splitTalkString(std::string(28 * 3 + 1, 'D'));
		ok = checkPack(legacyGeometryDialogPages.size() == 2
			&& legacyGeometryDialogPages.front().talkChar.size() == 28 * 3,
			resourcePack,
			"dialog keeps geometry-driven pagination for legacy INI files") && ok;
	}
	dialog.setTalkStr("Controller dialog page");
	dialog.setRunning(true);
	ok = checkPack(dialog.handleUIAction(UIAction::Cancel)
		&& dialog.result == erNone,
		resourcePack,
		"dialog consumes cancel without skipping script-owned state") && ok;
	for (int attempt = 0; attempt < 4 && dialog.result == erNone; attempt++)
	{
		ok = checkPack(dialog.handleUIAction(UIAction::Confirm),
			resourcePack,
			"dialog consumes semantic confirmation") && ok;
	}
	ok = checkPack(dialog.result == erOK,
		resourcePack,
		"dialog completes after revealing and advancing its production page") && ok;
	return ok;
}

bool testChooseController(const ResourcePackExpectation& resourcePack)
{
	bool ok = true;
	ChooseMenu ordinary;
	if (!checkPack(
		ordinary.getComponentByName<Label>("messageLabel") != nullptr
			&& ordinary.getComponentByName<ChooseTextButton>("selectA") != nullptr
			&& ordinary.getComponentByName<ChooseTextButton>("selectB") != nullptr,
		resourcePack,
		"choose loads its production controls"))
	{
		return false;
	}
	ok = checkPack(GamepadEssentialUITestAccess::prepareOrdinaryChoice(
		ordinary,
		"Choose one",
		{ "First", "Second" },
		{ true, true })
		&& GamepadEssentialUITestAccess::focusedChoice(ordinary) == "choice-0",
		resourcePack,
		"choose prepares a non-blocking production session on the first option") && ok;
	ok = checkPack(ordinary.handleUIAction(UIAction::Cancel)
		&& GamepadEssentialUITestAccess::choiceSessionActive(ordinary),
		resourcePack,
		"choose consumes cancel without cancelling a script choice") && ok;
	const bool ordinaryMoved = ordinary.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedChoice(ordinary) == "choice-1";
	ok = checkPack(ordinaryMoved,
		resourcePack,
		"choose navigates to the next production option") && ok;
	ok = checkPack(ordinary.handleUIAction(UIAction::Confirm),
		resourcePack,
		"choose consumes confirmation on the focused option") && ok;
	ok = checkPack(ordinary.getSelection() == 1
		&& !GamepadEssentialUITestAccess::choiceSessionActive(ordinary),
		resourcePack,
		"choose returns the original selected index and ends the session") && ok;

	ChooseMenu keyboard;
	ok = checkPack(GamepadEssentialUITestAccess::prepareOrdinaryChoice(
		keyboard,
		"Keyboard choice",
		{ "First", "Second", "Third" },
		{ true, true, true })
		&& GamepadEssentialUITestAccess::focusedChoice(keyboard) == "choice-0"
		&& GamepadEssentialUITestAccess::currentPageIndex(keyboard) == 0,
		resourcePack,
		"choose keyboard production fixture starts on its first concrete option") && ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			keyboard, KEY_UP, true)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-0"
			&& GamepadEssentialUITestAccess::
				choiceNavigationIndicatorMatchesFocus(keyboard),
		resourcePack,
		"choose keyboard owns a boundary direction and keeps its concrete marker")
		&& ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			keyboard, KEY_DOWN, true)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-1"
			&& GamepadEssentialUITestAccess::currentPageIndex(keyboard) == 0
			&& GamepadEssentialUITestAccess::
				choiceNavigationIndicatorMatchesFocus(keyboard),
		resourcePack,
		"choose keyboard down moves and visibly marks one concrete option"
		" without paging across the engine synthetic mouse refresh") && ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoicePointerFrame(
			keyboard, false)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-1"
			&& !GamepadEssentialUITestAccess::
				choiceNavigationIndicatorVisible(keyboard),
		resourcePack,
		"choose real pointer motion hides only the keyboard navigation marker")
		&& ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			keyboard, KEY_UP)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-0"
			&& GamepadEssentialUITestAccess::
				choiceNavigationIndicatorMatchesFocus(keyboard)
			&& GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
				keyboard, KEY_DOWN)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-1"
			&& GamepadEssentialUITestAccess::
				choiceNavigationIndicatorMatchesFocus(keyboard),
		resourcePack,
		"choose keyboard restores its concrete marker after real pointer input")
		&& ok;
	int previousWindowWidth = 0;
	int previousWindowHeight = 0;
	Engine::getInstance()->getWindowSize(
		previousWindowWidth, previousWindowHeight);
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoiceResizeFrame(
			keyboard, 1024, 720)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-1"
			&& GamepadEssentialUITestAccess::
				choiceNavigationIndicatorMatchesFocus(keyboard),
		resourcePack,
		"choose resize preserves its concrete keyboard focus and non-gamepad"
		" navigation marker") && ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoiceResizeFrame(
			keyboard, previousWindowWidth, previousWindowHeight)
			&& GamepadEssentialUITestAccess::focusedChoice(keyboard)
				== "choice-1"
			&& GamepadEssentialUITestAccess::
				choiceNavigationIndicatorMatchesFocus(keyboard),
		resourcePack,
		"choose resize restoration keeps its concrete keyboard focus") && ok;
	ok = checkPack(
		GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			keyboard, KEY_RETURN)
			&& keyboard.getSelection() == 1
			&& !GamepadEssentialUITestAccess::choiceSessionActive(keyboard),
		resourcePack,
		"choose keyboard confirms the focused concrete option") && ok;

	ChooseMenu immediateConfirm;
	ok = checkPack(GamepadEssentialUITestAccess::prepareOrdinaryChoice(
		immediateConfirm,
		"Choose one",
		{ "Hidden", "First visible", "Second visible" },
		{ false, true, true })
		&& GamepadEssentialUITestAccess::focusedChoice(immediateConfirm) == "choice-1"
		&& GamepadEssentialUITestAccess::choiceNavigationIndicatorMatchesFocus(immediateConfirm)
		&& GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(immediateConfirm, KEY_SPACE)
		&& immediateConfirm.getSelection() == 1
		&& !GamepadEssentialUITestAccess::choiceSessionActive(immediateConfirm),
		resourcePack,
		"choose highlights its first visible option before Space confirms its original index")
		&& ok;

	ChooseMenu sparse;
	ok = checkPack(GamepadEssentialUITestAccess::prepareOrdinaryChoice(
		sparse,
		"Sparse choices",
		{ "Hidden", "Visible one", "", "Visible three" },
		{ false, true, true, true })
		&& GamepadEssentialUITestAccess::focusedChoice(sparse) == "choice-1",
		resourcePack,
		"choose starts a sparse choice on the first visible original index") && ok;
	ok = checkPack(sparse.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedChoice(sparse) == "choice-3",
		resourcePack,
		"choose skips hidden and empty choices while navigating") && ok;
	ok = checkPack(sparse.handleUIAction(UIAction::Confirm)
		&& sparse.getSelection() == 3,
		resourcePack,
		"choose returns the sparse option's uncompressed script index") && ok;

	const std::vector<std::string> longOptions = makeLongChoiceOptions(48);
	const std::vector<bool> visibleOptions(longOptions.size(), true);
	ChooseMenu choosePlus;
	ok = checkPack(GamepadEssentialUITestAccess::prepareChoosePlus(
		choosePlus,
		"Paginated ChoosePlus",
		longOptions,
		visibleOptions)
		&& GamepadEssentialUITestAccess::currentPageCount(choosePlus) > 1,
		resourcePack,
		"ChoosePlus paginates long production choices") && ok;
	const std::string firstPageFocus =
		GamepadEssentialUITestAccess::focusedChoice(choosePlus);
	ok = checkPack(GamepadEssentialUITestAccess::focusChoice(
			choosePlus, "next-page")
		&& GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			choosePlus, KEY_RETURN, true)
		&& GamepadEssentialUITestAccess::currentPageIndex(choosePlus) == 1
		&& GamepadEssentialUITestAccess::focusedChoice(choosePlus) != firstPageFocus
		&& GamepadEssentialUITestAccess::
			choiceNavigationIndicatorMatchesFocus(choosePlus)
		&& choosePlus.handleUIAction(UIAction::PanelPrevious)
		&& GamepadEssentialUITestAccess::currentPageIndex(choosePlus) == 0
		&& choosePlus.handleUIAction(UIAction::PanelNext)
		&& GamepadEssentialUITestAccess::currentPageIndex(choosePlus) == 1
		&& choosePlus.handleUIAction(UIAction::PanelPrevious)
		&& GamepadEssentialUITestAccess::currentPageIndex(choosePlus) == 0,
		resourcePack,
		"ChoosePlus keyboard confirms its page control and preserves panel"
		" navigation") && ok;

	ChooseMenu multiple;
	ok = checkPack(GamepadEssentialUITestAccess::prepareMultipleChoice(
		multiple,
		"Select two",
		longOptions,
		visibleOptions,
		2,
		2)
		&& GamepadEssentialUITestAccess::currentPageCount(multiple) > 2
		&& multiple.handleUIAction(UIAction::PanelNext)
		&& GamepadEssentialUITestAccess::currentPageIndex(multiple) == 1,
		resourcePack,
		"multiple choice reaches a middle production page") && ok;
	std::vector<std::string> pageChoiceIds =
		GamepadEssentialUITestAccess::currentChoiceIds(multiple);
	if (!checkPack(pageChoiceIds.size() >= 2, resourcePack,
		"multiple choice middle page exposes at least two choices"))
	{
		return false;
	}
	ok = checkPack(GamepadEssentialUITestAccess::focusChoice(
			multiple, pageChoiceIds[0])
		&& GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			multiple, KEY_RETURN)
		&& multiple.getMultipleSelection().size() == 1
		&& GamepadEssentialUITestAccess::
			focusedChoiceIsSelectedAndNavigationHighlighted(multiple)
		&& GamepadEssentialUITestAccess::dispatchChoiceKeyboardFrame(
			multiple, KEY_RETURN, false, true)
		&& multiple.getMultipleSelection().size() == 1
		&& GamepadEssentialUITestAccess::
			focusedChoiceIsSelectedAndNavigationHighlighted(multiple),
		resourcePack,
		"multiple choice keyboard marks the selected navigation item and"
		" suppresses repeated confirmation") && ok;
	ok = checkPack(GamepadEssentialUITestAccess::focusChoice(
		multiple, pageChoiceIds[1])
		&& multiple.handleUIAction(UIAction::Confirm)
		&& multiple.getMultipleSelection().size() == 2,
		resourcePack,
		"multiple choice toggles the second selected option") && ok;
	ok = checkPack(GamepadEssentialUITestAccess::focusChoice(
		multiple, "previous-page")
		&& GamepadEssentialUITestAccess::focusChoice(multiple, "next-page")
		&& GamepadEssentialUITestAccess::focusChoice(multiple, "clear")
		&& GamepadEssentialUITestAccess::focusChoice(multiple, "confirm"),
		resourcePack,
		"multiple choice registers both footer rows after reaching the selection count") && ok;
	ok = checkPack(GamepadEssentialUITestAccess::focusChoice(
		multiple, "previous-page")
		&& multiple.handleUIAction(UIAction::NavigateRight)
		&& GamepadEssentialUITestAccess::focusedChoice(multiple) == "next-page",
		resourcePack,
		"multiple choice explicitly connects the pagination row horizontally") && ok;
	GamepadEssentialUITestAccess::focusChoice(multiple, "previous-page");
	ok = checkPack(multiple.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedChoice(multiple) == "clear",
		resourcePack,
		"multiple choice explicitly connects previous-page down to clear") && ok;
	GamepadEssentialUITestAccess::focusChoice(multiple, "next-page");
	ok = checkPack(multiple.handleUIAction(UIAction::NavigateDown)
		&& GamepadEssentialUITestAccess::focusedChoice(multiple) == "confirm",
		resourcePack,
		"multiple choice explicitly connects next-page down to confirm") && ok;
	GamepadEssentialUITestAccess::focusChoice(multiple, "clear");
	ok = checkPack(multiple.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedChoice(multiple) == "previous-page",
		resourcePack,
		"multiple choice explicitly connects clear up to previous-page") && ok;
	GamepadEssentialUITestAccess::focusChoice(multiple, "confirm");
	ok = checkPack(multiple.handleUIAction(UIAction::NavigateUp)
		&& GamepadEssentialUITestAccess::focusedChoice(multiple) == "next-page",
		resourcePack,
		"multiple choice explicitly connects confirm up to next-page") && ok;
	GamepadEssentialUITestAccess::focusChoice(multiple, "clear");
	ok = checkPack(multiple.handleUIAction(UIAction::Confirm)
		&& multiple.getMultipleSelection().empty()
		&& GamepadEssentialUITestAccess::choiceSessionActive(multiple),
		resourcePack,
		"multiple choice clear resets selections without ending the script choice") && ok;
	pageChoiceIds = GamepadEssentialUITestAccess::currentChoiceIds(multiple);
	ok = checkPack(GamepadEssentialUITestAccess::focusChoice(
		multiple, pageChoiceIds[0])
		&& multiple.handleUIAction(UIAction::Confirm)
		&& GamepadEssentialUITestAccess::focusChoice(multiple, pageChoiceIds[1])
		&& multiple.handleUIAction(UIAction::Confirm)
		&& multiple.getMultipleSelection().size() == 2,
		resourcePack,
		"multiple choice can select the required options again after clear") && ok;
	ok = checkPack(multiple.handleUIAction(UIAction::Cancel)
		&& GamepadEssentialUITestAccess::choiceSessionActive(multiple),
		resourcePack,
		"multiple choice consumes cancel without ending the session") && ok;
	GamepadEssentialUITestAccess::focusChoice(multiple, "confirm");
	ok = checkPack(multiple.handleUIAction(UIAction::Confirm)
		&& multiple.getMultipleSelection().size() == 2
		&& !GamepadEssentialUITestAccess::choiceSessionActive(multiple),
		resourcePack,
		"multiple choice confirms the required original selections") && ok;
	return ok;
}
}

bool runAuthoredSystemPageTests()
{
    const char* input = std::getenv("JXQY_TEST_SYSTEM_AUTHORED_COLLECTION");
    if (!input) return true;
    struct Row { std::string name, reference, source; };
    using Key = std::tuple<std::string, std::string, bool>;
    std::map<Key, std::vector<Row>> groups;
    std::ifstream stream(std::filesystem::u8path(input) / "system-runtime.tsv", std::ios::binary);
    std::stringstream combined;
    combined << stream.rdbuf();
    if (const char* fixture=std::getenv("JXQY_TEST_SYSTEM_FIXTURE_COLLECTION"))
    {
        std::ifstream cases(std::filesystem::u8path(fixture)/"system-runtime.tsv",std::ios::binary); combined<<cases.rdbuf();
    }
    std::string line;
    while (std::getline(combined, line))
    {
        std::istringstream fields(line); std::string pack, page, theme; Row row;
        if (std::getline(fields,pack,'\t') && std::getline(fields,page,'\t') && std::getline(fields,theme,'\t')
            && std::getline(fields,row.name,'\t') && std::getline(fields,row.reference,'\t') && std::getline(fields,row.source))
            groups[{pack,page,theme=="1"}].push_back(row);
    }
    if (!check(!groups.empty(), "read production-authored system pages")) return false;
    const auto state = makeUniqueTestDirectory("jxqy-authored-system-state");
    std::filesystem::create_directories(state);
    const auto oldRoot=File::getActiveResourceRoot();
    File::setSharedApplicationRootForTests(state.u8string());
    const bool oldTheme=Config::useQingyuUi; const float oldMusic=Config::getMusicVolume(), oldSound=Config::getSoundVolume(), oldSpeed=Config::getGameSpeed();
    auto* engine=Engine::getInstance(); int oldWidth=0,oldHeight=0; engine->getWindowSize(oldWidth,oldHeight);
    const auto assets=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    engine->setFontName((assets/"engine/font/font.ttf").u8string());
    bool ok=true; int scene=0; const char* artifacts=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
    std::ofstream metrics;
    if (artifacts) { std::filesystem::create_directories(std::filesystem::u8path(artifacts)); metrics.open(std::filesystem::u8path(artifacts)/"authored-system.tsv"); }
    for (const auto& group:groups)
    {
        const auto pack=std::filesystem::u8path(std::get<0>(group.first)); const auto& page=std::get<1>(group.first); const bool themed=std::get<2>(group.first);
        std::ifstream profile(pack/"game_profile.ini",std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(profile)),std::istreambuf_iterator<char>());
        ResourceManifest identity; identity.loadFromBuffer(text.data(),static_cast<int>(text.size()));
        const auto resolved=RuntimeResource::resolveExactResourceSelection(pack.parent_path(),identity.id);
        if (!check(resolved.succeeded(),"resolve authored system package")) { ok=false; continue; }
        const auto& selection=resolved.selection;
        ResourceManagerPolicyTestAccess manifest(selection.activeManifest);
        File::setActiveResourceRoot(state.u8string());
        std::vector<std::string> ui,content;
        if (selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for (const auto& root:selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
        if (!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for (const auto& root:selection.orderedContentRoots) content.push_back(root.root.u8string());
        File::setResourceFallbackRoots(content); File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        Config::useQingyuUi=themed; BaseComponent().tryCleanRes();
        auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));
        auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
        if (!check(renderer!=nullptr,"create authored system software renderer")) { ok=false; continue; }
        auto* previousRenderer=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
        {
            std::unique_ptr<GameManager> game;
            if (page!="title") { game=std::make_unique<GameManager>(); game->global.applyResourceManifestFeatures(selection.activeManifest); game->global.loadUiSettings(); }
            else ok=check(GameManager::getInstance()==nullptr,"ordinary title has no GameManager and ignores Qingyu replacement") && ok;
            std::shared_ptr<ConfigDrivenPanel> owner;
            if (page=="title") { owner=std::make_shared<Title>(true); owner->init(); }
            else if (page=="system") owner=std::make_shared<System>();
            else if (page=="option") owner=std::make_shared<Option>();
            else owner=std::make_shared<YesNo>(u8"编辑产物确认示例");
            if (identity.id=="SYSTEM_PARTIAL_TEST") ok=check(owner->getComponentByName("unused")==nullptr,"inactive partial aggregate components remain inactive after authoring") && ok;
            owner->visible=true;
            for (const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
            {
                GamepadEssentialUITestAccess::setLogicalSize(viewport.x,viewport.y);
                GamepadEssentialUITestAccess::resizeElementTree(*owner,viewport.x,viewport.y);
                std::shared_ptr<BaseComponent> marked;
                bool flatArtwork=false;
                bool frameOk=true;
                for (const auto& row:group.second)
                {
                    INIReader ini(row.reference); std::error_code error;
                    frameOk=check(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(row.reference)),std::filesystem::u8path(row.source),error)
                        && !error,"runtime selects the exact editor-reported resource source") && frameOk;
                    if (row.name=="window") continue;
                    auto component=owner->getComponentByName(row.name);
                    if (auto confirmation=std::dynamic_pointer_cast<YesNo>(owner))
                    {
                        if (row.name=="yes") component=confirmation->yes;
                        if (row.name=="no") component=confirmation->no;
                        if (row.name=="label") component=confirmation->label;
                    }
                    if (row.name=="music/slideBtn")
                    {
                        auto scrollbar=owner->getComponentByName<Scrollbar>("music");
                        component=scrollbar?scrollbar->slideBtn:nullptr;
                        const int width=scrollbar && scrollbar->fitTrack && scrollbar->style==ssVertical?scrollbar->rect.w:ini.GetInteger("Init","Width",0);
                        const int height=scrollbar && scrollbar->fitTrack && scrollbar->style==ssHorizontal?scrollbar->rect.h:ini.GetInteger("Init","Height",0);
                        frameOk=check(component && component->rect.w==width && component->rect.h==height,"runtime loads the authored fixed slider child size") && frameOk;
                        flatArtwork=ini.GetBoolean("Init","Flat",false);
                    }
                    else if (component)
                    {
                        float sx=1,sy=1; int ox=0,oy=0; owner->getChildScaleFactor(sx,sy); owner->getChildLayoutOffset(ox,oy);
                        const Rect expected{owner->rect.x+ox+static_cast<int>(ini.GetInteger("Init","Left",0)*sx),
                            owner->rect.y+oy+static_cast<int>(ini.GetInteger("Init","Top",0)*sy),
                            static_cast<int>(ini.GetInteger("Init","Width",0)*sx),static_cast<int>(ini.GetInteger("Init","Height",0)*sy)};
                        frameOk=check(component->rect.x==expected.x && component->rect.y==expected.y && component->rect.w==expected.w && component->rect.h==expected.h,
                            "authored system component rectangle survives viewport resize: "+identity.id+" / "+page+" / "+row.name) && frameOk;
                    }
                    frameOk=check(component!=nullptr,"authored fixed function exists at runtime") && frameOk;
                    if (component)
                    {
                        metrics<<identity.id<<'\t'<<page<<'\t'<<themed<<'\t'<<viewport.x<<'x'<<viewport.y<<'\t'<<row.name<<'\t'
                            <<component->rect.x<<'\t'<<component->rect.y<<'\t'<<component->rect.w<<'\t'<<component->rect.h<<'\n';
                        if (row.name!="label" && (page!="option" || row.name=="music/slideBtn")) marked=component;
                    }
                }
                engine->renderClear(0,0,0,255); owner->drawAll();
                auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));
                bool blue=false;
                if (pixels && marked)
                    for (int offset:{3,5})
                    {
                        Uint8 red=0,green=0,channelBlue=0,alpha=0;
                        if (SDL_ReadSurfacePixel(pixels.get(),marked->rect.x+std::min(offset,marked->rect.w/2),marked->rect.y+std::min(offset,marked->rect.h/2),&red,&green,&channelBlue,&alpha))
                            blue|=std::abs(red-(flatArtwork?44:30))<=2 && std::abs(green-(flatArtwork?84:170))<=2 && std::abs(channelBlue-(flatArtwork?70:220))<=2;
                    }
                frameOk=check(blue,"editor-authored button or slider artwork is actually drawn: "+identity.id+" / "+page) && frameOk;
                if (artifacts && pixels && (viewport.x==640 || !frameOk))
                    IMG_SavePNG(pixels.get(),(std::filesystem::u8path(artifacts)/("system-runtime-"+std::to_string(scene)+"-"+std::to_string(viewport.x)+".png")).u8string().c_str());
                if (auto confirmation=std::dynamic_pointer_cast<YesNo>(owner))
                {
                    frameOk=check(confirmation->label->getStr()==u8"编辑产物确认示例","confirmation caller text survives resize") && frameOk;
                    confirmation->result=erNone;
                    frameOk=check(GamepadEssentialUITestAccess::clickControl(*confirmation,confirmation->no,false) && confirmation->result==erExit,"authored cancel click does not confirm") && frameOk;
                    confirmation->result=erNone;
                    frameOk=check(GamepadEssentialUITestAccess::clickControl(*confirmation,confirmation->yes,false) && confirmation->result==erOK,"authored yes click confirms") && frameOk;
                }
                if (auto system=std::dynamic_pointer_cast<System>(owner))
                {
                    system->result=erNone;
                    frameOk=check(GamepadEssentialUITestAccess::clickControl(*system,system->returnBtn,false) && system->result==erOK,"authored system return pointer hit") && frameOk;
                }
                if (auto option=std::dynamic_pointer_cast<Option>(owner))
                {
                    const bool checkboxPresent=option->musicCB && option->musicCB->activated && option->musicCB->rect.w>0 && option->musicCB->rect.h>0;
                    if (checkboxPresent)
                    {
                        const bool before=option->musicCB->checked;
                        frameOk=check(GamepadEssentialUITestAccess::clickControl(*option,option->musicCB,false) && option->musicCB->checked!=before,"authored mute checkbox pointer hit") && frameOk;
                    }
                    metrics<<identity.id<<'\t'<<page<<'\t'<<themed<<'\t'<<viewport.x<<'x'<<viewport.y<<"\tmusic-checkbox-pointer\t"<<(checkboxPresent?"executed":"not-applicable-zero-or-disabled")<<'\n';
                    option->music->setPosition(option->music->min+(option->music->max-option->music->min)/2);
                    frameOk=check(GamepadEssentialUITestAccess::clickControl(*option,option->music->slideBtn,false),"authored slider thumb pointer path") && frameOk;
                    frameOk=check(GamepadEssentialUITestAccess::clickAuthoredMusicTrack(*option),"authored music track pointer preserves page-step and value mapping") && frameOk;
                }
                if (auto title=std::dynamic_pointer_cast<Title>(owner))
                {
                    frameOk=check(GamepadEssentialUITestAccess::pressAuthoredTitleButton(*title,title->getComponentByName<Button>("initBtn")),"edited title button receives transformed press without starting a game") && frameOk;
                    const auto exit=title->getComponentByName<Button>("exitBtn");
                    frameOk=check(exit && GamepadEssentialUITestAccess::clickTitleAt(*title,{exit->rect.x+exit->rect.w/2,exit->rect.y+exit->rect.h/2},false),"authored title aspect-fit exit pointer hit") && frameOk;
                }
                if (!frameOk && artifacts)
                {
                    engine->renderClear(0,0,0,255); owner->drawAll();
                    auto failure=make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));
                    if (failure) IMG_SavePNG(failure.get(),(std::filesystem::u8path(artifacts)/("system-input-failure-"+std::to_string(scene)+"-"+std::to_string(viewport.x)+".png")).u8string().c_str());
                }
                ok=frameOk && ok;
            }
            if (page=="title")
            {
                YesNo global(u8"标题全局确认");
                INIReader definition("ini/ui/yesno/yesno.menu.ini"); std::string yesReference;
                for (const auto& section:definition.GetSectionNames()) if (definition.Get(section,"name","")=="yes") yesReference=definition.Get(section,"file","");
                INIReader original(yesReference); float sx=1,sy=1; int ox=0,oy=0; global.getChildScaleFactor(sx,sy); global.getChildLayoutOffset(ox,oy);
                ok=check(global.yes && global.yes->rect.x==global.rect.x+ox+static_cast<int>(original.GetInteger("Init","Left",0)*sx),
                    "title-level confirmation selects the authored original entry even when the requested theme is Qingyu") && ok;
                ok=check(GamepadEssentialUITestAccess::clickControl(global,global.no,false) && global.result==erExit,"global confirmation defaults and cancels without confirming") && ok;
            }
        }
        GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer); SDL_DestroyRenderer(renderer); ++scene;
    }
    Config::useQingyuUi=oldTheme; Config::setMusicVolume(oldMusic); Config::setSoundVolume(oldSound); Config::setGameSpeed(oldSpeed);
    GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);
    File::setActiveResourceRoot(oldRoot); File::setResourceFallbackRoots({}); File::setUiResourceFallbackRoots({}); File::setSharedApplicationRootForTests("");
    std::filesystem::remove_all(state);
    return ok;
}

bool runAuthoredStoragePageTests()
{
    const auto assets = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "assets";
    auto* engine = Engine::getInstance();
    engine->setFontName((assets / "engine/font/font.ttf").u8string());
    bool ok = true;
    {
        auto surface = make_shared_surface(SDL_CreateSurface(400, 300, SDL_PIXELFORMAT_ARGB8888));
        auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
        if (!check(renderer != nullptr, "ListBox font regression software renderer")) return false;
        auto* previous = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
        {
            ListBox list;
            for (int font : {0, 17}) for (bool fit : {false, true})
            {
                INIReader ini;
                for (const auto& field : std::vector<std::pair<std::string, int>>{{"Left",20},{"Top",20},{"Width",220},{"Height",180},{"ItemCount",3},{"ItemHeight",31}})
                    ini.SetInteger("Init", field.first, field.second);
                ini.SetBoolean("Init", "FitItems", fit);
                ini.SetColor("Init", "Color", 0xFF1E5082); ini.SetColor("Init", "SelColor", 0xFFC8283C);
                if (font) ini.SetInteger("Init", "Font", font);
                for (int i=1; i<=3; ++i) ini.Set("Items", std::to_string(i), u8"记录中文");
                list.initFromIni(ini); list.setChildRectReferToParent(); list.visible = true; list.setSelectedIndex(1);
                ok = check(list.itemSize == (font ? font : 20) && list.itemHeight == (fit ? 60 : 31), "ListBox reads optional Font, preserves default 20 and actual FitItems row height") && ok;
                int width=0,height=0;
                auto image = IMP::loadImage(list.itemButton[1]->image[0], 0);
                ok = check(image && engine->getImageSize(image,width,height) && height > 0, "ListBox creates the real selected text texture") && ok;
                engine->renderClear(0,0,0,255); list.drawAll();
                auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer,nullptr)); int selected=0, ordinary=0;
                if (pixels) for (int y=0;y<pixels->h;++y) for(int x=0;x<pixels->w;++x)
                {
                    Uint8 r=0,g=0,b=0,a=0;
                    if (!SDL_ReadSurfacePixel(pixels.get(),x,y,&r,&g,&b,&a)) continue;
                    selected += r>150 && g<90 && b<100; ordinary += b>80 && r<80 && g>35;
                }
                ok = check(pixels && selected>20 && ordinary>20 && selected < 220*list.itemHeight/2, "ListBox draw branch colors selected glyphs without a selected-row background") && ok;
            }
        }
        GamepadEssentialUITestAccess::exchangeRenderer(previous); SDL_DestroyRenderer(renderer);
    }
    const char* input = std::getenv("JXQY_TEST_STORAGE_AUTHORED_COLLECTION");
    if (!input) return ok;
    struct Row { std::string name, reference, source; };
    std::map<std::tuple<std::string,std::string,bool>,std::vector<Row>> groups;
    std::ifstream stream(std::filesystem::u8path(input)/"storage-runtime.tsv",std::ios::binary); std::string line;
    while (std::getline(stream,line))
    {
        std::istringstream fields(line); std::string pack,page,theme; Row row;
        if (std::getline(fields,pack,'\t') && std::getline(fields,page,'\t') && std::getline(fields,theme,'\t')
            && std::getline(fields,row.name,'\t') && std::getline(fields,row.reference,'\t') && std::getline(fields,row.source))
            groups[{pack,page,theme=="1"}].push_back(row);
    }
    if (!check(groups.size()==12,"read all twelve production-authored storage page/theme cases")) return false;
    const auto state=makeUniqueTestDirectory("jxqy-authored-storage-state"); std::filesystem::create_directories(state);
    const auto oldRoot=File::getActiveResourceRoot(), oldNamespace=File::getActiveSaveNamespace();
    const bool oldTheme=Config::useQingyuUi; int oldWidth=0,oldHeight=0; engine->getWindowSize(oldWidth,oldHeight);
    File::setActiveResourceRoot(state.u8string()); File::setSharedApplicationRootForTests(state.u8string());
    const char* artifacts=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY"); std::ofstream metrics;
    if (artifacts) { std::filesystem::create_directories(std::filesystem::u8path(artifacts)); metrics.open(std::filesystem::u8path(artifacts)/"authored-storage.tsv"); }
    for (const auto& group:groups)
    {
        const auto pack=std::filesystem::u8path(std::get<0>(group.first)); const auto page=std::get<1>(group.first); const bool themed=std::get<2>(group.first);
        std::ifstream profile(pack/"game_profile.ini",std::ios::binary); const std::string text((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest identity; identity.loadFromBuffer(text.data(),static_cast<int>(text.size()));
        const auto resolved=RuntimeResource::resolveExactResourceSelection(pack.parent_path(),identity.id);
        if (!check(resolved.succeeded(),"resolve production-authored storage package")) { ok=false; continue; }
        const auto& selection=resolved.selection; ResourceManagerPolicyTestAccess manifest(selection.activeManifest);
        std::vector<std::string> ui,content;
        if (selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for (const auto& root:selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
        if (!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for (const auto& root:selection.orderedContentRoots) content.push_back(root.root.u8string());
        // Only unrelated world-menu prerequisites fall back to the read-only originals.
        // Every authored page reference below is still checked against the editor's exact source.
        ui.push_back(selection.commonResourceRoot.u8string());
        ui.push_back((assets/pack.filename()).u8string()); ui.push_back((assets/"common").u8string());
        content.push_back((assets/pack.filename()).u8string()); content.push_back((assets/"common").u8string());
        File::setResourceFallbackRoots(content); File::setUiResourceFallbackRoots(ui,true,"");
        File::setActiveSaveNamespace("storage-"+identity.id+(themed?"-qingyu":"-original")); Config::useQingyuUi=themed; BaseComponent().tryCleanRes();
        auto shot=make_shared_surface(SDL_CreateSurface(64,48,SDL_PIXELFORMAT_ARGB8888));
        if (!shot) return false;
        SDL_FillSurfaceRect(shot.get(),nullptr,SDL_MapSurfaceRGBA(shot.get(),0,0,0,0));
        SDL_Rect contentBounds{8,6,48,36}; SDL_FillSurfaceRect(shot.get(),&contentBounds,SDL_MapSurfaceRGBA(shot.get(),40,190,80,255));
        const auto seed=state/"storage-shot.png";
        ok=check(IMG_SavePNG(shot.get(),seed.u8string().c_str()),"encode isolated screenshot fixture") && ok;
        std::ifstream shotInput(seed,std::ios::binary); const std::string shotBytes((std::istreambuf_iterator<char>(shotInput)),{});
        ok=check(File::writeFileChecked("save/shot/rpg1.png",shotBytes.data(),static_cast<int>(shotBytes.size()))
            && File::writeFileChecked("asf/goods/u3-a3-test.png",shotBytes.data(),static_cast<int>(shotBytes.size())),"route screenshot and item artwork fixtures only to isolated state") && ok;
        auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888)); auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
        if (!check(renderer!=nullptr,"authored storage renderer")) { ok=false; continue; }
        auto* previousRenderer=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
        {
            GameManager game; game.global.applyResourceManifestFeatures(selection.activeManifest); game.global.loadUiSettings(); game.goodsManager.configureLayout();
            engine->setFontName((assets/"engine/font/font.ttf").u8string());
            std::cerr<<"U3-A3 "<<identity.id<<" / "<<page<<" / "<<themed<<std::endl;
            if (check(game.initMenu() && game.menu->bottomMenu && game.menu->goodsMenu && game.menu->toolTip,
                "initialize the production world menu context before opening storage pages"))
            {
            std::shared_ptr<ConfigDrivenPanel> owner;
            if (page=="saveload") owner=std::make_shared<SaveLoad>(true,true); else owner=std::make_shared<BuySellMenu>();
            owner->visible=true;
            for (const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
            {
                GamepadEssentialUITestAccess::setLogicalSize(viewport.x,viewport.y); GamepadEssentialUITestAccess::resizeElementTree(*owner,viewport.x,viewport.y);
                bool frameOk=true;
                for (const auto& row:group.second)
                {
                    std::error_code error;
                    frameOk=check(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(row.reference)),std::filesystem::u8path(row.source),error) && !error,"runtime reads the exact authored storage source") && frameOk;
                    if (row.name=="window") continue;
                    INIReader ini(row.reference); auto component=owner->getComponentByName(row.name);
                    if (row.name=="scrollbar/slideBtn")
                    {
                        auto scroll=owner->getComponentByName<Scrollbar>("scrollbar"); component=scroll?scroll->slideBtn:nullptr;
                        frameOk=check(component && component->rect.w==(scroll->fitTrack&&scroll->style==ssVertical?scroll->rect.w:ini.GetInteger("Init","Width",0)),"relative authored shop thumb geometry") && frameOk;
                    }
                    else if (component)
                    {
                        float sx=1,sy=1; int ox=0,oy=0; owner->getChildScaleFactor(sx,sy); owner->getChildLayoutOffset(ox,oy);
                        frameOk=check(component->rect.x==owner->rect.x+ox+static_cast<int>(ini.GetInteger("Init","Left",0)*sx)
                            && component->rect.y==owner->rect.y+oy+static_cast<int>(ini.GetInteger("Init","Top",0)*sy)
                            && component->rect.w==static_cast<int>(ini.GetInteger("Init","Width",0)*sx)
                            && component->rect.h==static_cast<int>(ini.GetInteger("Init","Height",0)*sy),"authored storage rectangle survives resize: "+identity.id+" / "+page+" / "+row.name) && frameOk;
                    }
                    frameOk=check(component!=nullptr,"authored fixed storage component exists") && frameOk;
                    if (component) metrics<<identity.id<<'\t'<<page<<'\t'<<themed<<'\t'<<viewport.x<<'x'<<viewport.y<<'\t'<<row.name<<'\t'<<component->rect.x<<'\t'<<component->rect.y<<'\t'<<component->rect.w<<'\t'<<component->rect.h<<'\n';
                }
                if (auto save=std::dynamic_pointer_cast<SaveLoad>(owner))
                {
                    auto list=save->listBox;
                    if (!check(list && !list->itemButton.empty(),"authored save slot list")) { ok=false; continue; }
                    int glyphWidth=0,glyphHeight=0;
                    frameOk=check(engine->getImageSize(IMP::loadImage(list->itemButton[0]->image[0],0),glyphWidth,glyphHeight)
                        && glyphWidth>0 && glyphHeight>0,"authored slot label has a real text texture") && frameOk;
                    frameOk=check(list->itemSize==17 && list->color==0xFF1E5082 && list->selColor==0xFFC8283C
                        && list->fitItems && list->itemHeight==list->rect.h/list->itemCount && list->itemName[0]==u8"旅途一", "editor-authored ListBox font, colors, labels and fitted effective count reach runtime") && frameOk;
                    frameOk=check(GamepadEssentialUITestAccess::clickControl(*save,list->itemButton[0],false) && save->index==0,"pointer selects the moved authored save row") && frameOk;
                    frameOk=check(save->snap && save->snap->stretch && save->snap->cropContent && IMP::loadImage(save->snap->impImage,0),"selected screenshot uses runtime crop and stretch") && frameOk;
                    if (save->snap)
                    {
                        engine->renderClear(0,0,0,255); save->snap->drawAll();
                        auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));
                        const Rect rect=save->snap->rect; int fittedWidth=rect.w;
                        if (save->snap->keepAspect) fittedWidth=static_cast<int>(48*std::min(rect.w/48.0,rect.h/36.0));
                        Uint8 r=0,g=0,b=0,a=0;
                        frameOk=check(pixels && SDL_ReadSurfacePixel(pixels.get(),rect.x+(rect.w-fittedWidth)/2+3,rect.y+rect.h/2,&r,&g,&b,&a)
                            && g>150 && r<80 && b<120,"actual screenshot drawing crops its transparent border before stretch/aspect fit") && frameOk;
                    }
                    save->result=erNone; game.inEvent=true;
                    GamepadEssentialUITestAccess::clickControl(*save,save->saveBtn,false); frameOk=check(save->result==erNone,"authored save retains event gate") && frameOk; game.inEvent=false;
                    game.global.data.saveDisabled=true; GamepadEssentialUITestAccess::clickControl(*save,save->saveBtn,false);
                    frameOk=check(save->result==erNone,"authored save retains saveDisabled gate") && frameOk; game.global.data.saveDisabled=false;
                    GamepadEssentialUITestAccess::clickControl(*save,save->saveBtn,false); frameOk=check(save->result==erSave,"pointer returns a save request, not a data write") && frameOk;
                    save->result=erNone; GamepadEssentialUITestAccess::clickControl(*save,list->itemButton[1],false); GamepadEssentialUITestAccess::clickControl(*save,save->loadBtn,false);
                    frameOk=check(save->index==1 && save->result==erNone,"empty authored save row cannot load") && frameOk;
                    frameOk=check(writeSaveMarker(1),"isolated save marker") && frameOk;
                    GamepadEssentialUITestAccess::clickControl(*save,list->itemButton[0],false); GamepadEssentialUITestAccess::clickControl(*save,save->loadBtn,false);
                    frameOk=check(save->result==erLoad,"pointer returns a load request for the existing slot") && frameOk;
                    if (list->itemCount==SaveSlots::Automatic)
                    {
                        GamepadEssentialUITestAccess::clickControl(*save,list->itemButton.back(),false);
                        frameOk=check(save->index==SaveSlots::Automatic-1 && !save->saveBtn->visible && !save->saveBtn->activated,"automatic slot stays unavailable for manual save") && frameOk;
                    }
                    save->result=erNone; GamepadEssentialUITestAccess::clickControl(*save,save->exitBtn,false);
                    frameOk=check(save->result==erOK,"pointer closes authored save page") && frameOk;
                    if (viewport.x==640)
                    {
                        SaveLoad loadOnly(false,true), saveOnly(true,false);
                        frameOk=check(!loadOnly.saveBtn->visible && !saveOnly.loadBtn->visible,"authored load-only and save-only modes preserve control visibility") && frameOk;
                        GamepadEssentialUITestAccess::clickControl(loadOnly,loadOnly.listBox->itemButton[0],false);
                        GamepadEssentialUITestAccess::clickControl(loadOnly,loadOnly.loadBtn,false);
                        GamepadEssentialUITestAccess::clickControl(saveOnly,saveOnly.listBox->itemButton[0],false);
                        GamepadEssentialUITestAccess::clickControl(saveOnly,saveOnly.saveBtn,false);
                        frameOk=check(loadOnly.result==erLoad && saveOnly.result==erSave,"mode-specific authored controls keep their input results") && frameOk;
                    }
                }
                else if (auto shop=std::dynamic_pointer_cast<BuySellMenu>(owner))
                {
                    frameOk=check(shop->scrollbar && !shop->item.empty() && shop->scrollbar->pageSize==static_cast<int>(shop->item.size()),"authored shop keeps continuous item count and runtime page size") && frameOk;
                    frameOk=check(shop->item[0]->fontSize==19 && shop->item[0]->color==0xFF123456,"editor-authored shop quantity style reaches runtime") && frameOk;
                    const std::string good="[Init]\nName=U3 A3 Goods\nKind="+std::to_string(gkNormal)+"\nCost=100\nSellPrice=50\nImage=u3-a3-test.png\nIcon=u3-a3-test.png\n";
                    frameOk=check(File::writeFileChecked("ini/goods/u3-a3-test.ini",good.data(),static_cast<int>(good.size())),"isolated shop goods fixture") && frameOk;
                    shop->addChild(game.menu->goodsMenu);
                    game.goodsManager.clearItem(); game.player->money=1000; shop->clearGoodsList(); shop->bsKind=bsBuy; shop->numberValid=true;
                    frameOk=check(shop->addGoodsItem("u3-a3-test.ini",20),"shop loads real goods fixture") && frameOk;
                    shop->scrollbar->setPosition(shop->scrollbar->min); shop->updateGoods();
                    for (auto& item:shop->item) if (item) item->dragType=dtBuy;
                    GamepadEssentialUITestAccess::clickControl(*shop,shop->item[0],false,MBC_MOUSE_RIGHT);
                    frameOk=check(game.goodsManager.getItemNum("u3-a3-test.ini")==1 && game.player->money==900,"right pointer at moved shop item buys the mapped goods") && frameOk;
                    if (themed)
                    {
                        auto money=shop->getComponentByName<Label>("money"), hint=shop->getComponentByName<Label>("hint");
                        std::string expectedMoney;
                        for (const auto& definition:shop->getComponentDefinitions()) if (definition.name=="money")
                            frameOk=check(definition.bind=="player.money" && convert::formatIntegerValues(definition.format,{game.player->money},expectedMoney),"authored money keeps its production binding and format") && frameOk;
                        frameOk=check(money && hint && money->fontSize==17 && money->color==0xFF1D9B6F
                            && hint->fontSize==13 && hint->color==0xFF785A28 && hint->getStr()==u8"选择货品后交易（调整）"
                            && money->getStr()==expectedMoney,"authored money and hint display styles reach runtime while amount is still dynamic") && frameOk;
                    }
                    frameOk=check(game.menu->goodsMenu->item.size()>1 && GamepadEssentialUITestAccess::dragStorageControl(*shop,shop->item[0],game.menu->goodsMenu->item[1])
                        && game.goodsManager.getItemNum("u3-a3-test.ini")==2 && game.player->money==800,"real pointer drag buys into a legal empty bag slot") && frameOk;
                    const auto occupiedBagItem = [&]()
                    {
                        for (const auto& slot : game.menu->goodsMenu->item)
                            if (slot && game.goodsManager.isStoreIndex(slot->dragIndex)
                                && game.goodsManager.goodsListExists(slot->dragIndex)
                                && game.goodsManager.goodsList[slot->dragIndex].iniFile=="u3-a3-test.ini") return slot;
                        return std::shared_ptr<Item>();
                    };
                    // The production drop exchanges the merged stack into the requested empty slot.
                    const auto saleSource = occupiedBagItem();
                    frameOk=check(saleSource==game.menu->goodsMenu->item[1]
                        && !game.goodsManager.goodsListExists(game.menu->goodsMenu->item[0]->dragIndex),"shop drop moves the merged stack, so the old first slot is empty") && frameOk;
                    shop->bsKind=bsSell;
                    if (saleSource) GamepadEssentialUITestAccess::clickControl(*shop,saleSource,false,MBC_MOUSE_RIGHT);
                    frameOk=check(game.goodsManager.getItemNum("u3-a3-test.ini")==1 && game.player->money==850,"right pointer in the player bag sells through the real shop route") && frameOk;
                    GamepadEssentialUITestAccess::clickControl(*shop,shop->item[0],false,MBC_MOUSE_RIGHT);
                    frameOk=check(game.goodsManager.getItemNum("u3-a3-test.ini")==2 && game.player->money==750,"sold goods remain available for buyback") && frameOk;
                    shop->bsKind=bsBuy; shop->canSellSelfGoods=false;
                    const auto protectedSaleSource = occupiedBagItem();
                    frameOk=check(protectedSaleSource!=nullptr,"buy-only rejection uses an occupied player slot") && frameOk;
                    if (protectedSaleSource) GamepadEssentialUITestAccess::clickControl(*shop,protectedSaleSource,false,MBC_MOUSE_RIGHT);
                    frameOk=check(game.goodsManager.getItemNum("u3-a3-test.ini")==2 && game.player->money==750,"buy-only mode still rejects player sales") && frameOk;
                    shop->scrollbar->setPosition(shop->scrollbar->min);
                    GamepadEssentialUITestAccess::clickControl(*shop,shop->scrollbar,false);
                    frameOk=check(shop->scrollbar->position>shop->scrollbar->min && shop->scrollbar->position<=shop->scrollbar->max,"pointer hits the moved shop scrollbar track") && frameOk;
                    const int last=shop->scrollbar->max; shop->scrollbar->setPosition(last); shop->updateGoods();
                    frameOk=check(shop->item.back()->dragIndex>=0 && shop->item.back()->dragIndex<BUYSELL_GOODS_COUNT,"shop last page mapping remains in range") && frameOk;
                    GamepadEssentialUITestAccess::clickControl(*shop,shop->closeBtn,false);
                    frameOk=check(!GamepadEssentialUITestAccess::storageRunning(*shop),"pointer closes the shop session") && frameOk;
                }
                engine->renderClear(12,18,16,255); owner->visible=true; owner->drawAll();
                auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,nullptr)); frameOk=check(pixels!=nullptr,"authored storage produces a real offscreen frame") && frameOk;
                if (artifacts && pixels)
                {
                    const auto path=std::filesystem::u8path(artifacts)/(identity.id+"-"+page+(themed?"-qingyu-":"-original-")+std::to_string(viewport.x)+"x"+std::to_string(viewport.y)+".png");
                    frameOk=check(IMG_SavePNG(pixels.get(),path.u8string().c_str()),"write authored storage frame") && frameOk;
                }
                ok=frameOk && ok;
            }
            }
            else ok=false;
        }
        if (page=="saveload")
        {
            ok=check(GameManager::getInstance()==nullptr,"title save-load opens without a GameManager") && ok;
            auto titleSave=std::make_shared<SaveLoad>(false,true);
            for (const Point viewport:{Point{640,480},Point{1280,720}})
            {
                GamepadEssentialUITestAccess::setLogicalSize(viewport.x,viewport.y);
                GamepadEssentialUITestAccess::resizeElementTree(*titleSave,viewport.x,viewport.y);
                bool exact=false;
                for (const auto& definition:titleSave->getComponentDefinitions()) if (definition.name=="listBox")
                    for (const auto& row:group.second) if (row.name=="listBox")
                    {
                        std::error_code error;
                        exact=std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(definition.file)),std::filesystem::u8path(row.source),error) && !error;
                    }
                ok=check(exact && titleSave->listBox && titleSave->listBox->itemSize==17
                    && !titleSave->saveBtn->visible,"title candidate reads the same authored source with its own load-only mode") && ok;
                if (titleSave->listBox && !titleSave->listBox->itemButton.empty())
                {
                    titleSave->result=erNone;
                    GamepadEssentialUITestAccess::clickControl(*titleSave,titleSave->listBox->itemButton[0],false);
                    GamepadEssentialUITestAccess::clickControl(*titleSave,titleSave->loadBtn,false);
                    ok=check(titleSave->result==erLoad,"title-level pointer input loads the isolated existing slot") && ok;
                }
            }
        }
        GamepadEssentialUITestAccess::exchangeRenderer(previousRenderer); SDL_DestroyRenderer(renderer);
    }
    Config::useQingyuUi=oldTheme; GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);
    File::setActiveResourceRoot(oldRoot); File::setActiveSaveNamespace(oldNamespace); File::setResourceFallbackRoots({}); File::setUiResourceFallbackRoots({}); File::setSharedApplicationRootForTests(oldRoot);
    std::filesystem::remove_all(state);
    return ok;
}

bool runAuthoredConversationTests()
{
    auto* engine=Engine::getInstance();
    const auto assets=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    const auto state=makeUniqueTestDirectory("jxqy-conversation-template");std::filesystem::create_directories(state/"ini/ui/choose");
    const auto oldRoot=File::getActiveResourceRoot();int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);
    File::setActiveResourceRoot(state.u8string());File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({},true,"");
    engine->setFontName((assets/"engine/font/font.ttf").u8string());
    const auto write=[&](const std::string& name,const std::string& text) {std::ofstream file(state/"ini/ui/choose"/name,std::ios::binary);file<<text;return bool(file);};
    bool ok=write("choose.menu.ini","[menu]\nwindow=ini/ui/choose/window.ini\n[component1]\nname=messageLabel\ntype=Label\nfile=ini/ui/choose/message.ini\n[component2]\nname=selectA\ntype=ChooseTextButton\nfile=ini/ui/choose/local-a.ini\n[component3]\nname=selectB\ntype=ChooseTextButton\nfile=ini/ui/choose/local-b.ini\n");
    ok=write("window.ini","[Init]\nWidth=600\nHeight=330\nAlign=alBottomCenter\nAlignY=-96\n")&&ok;
    ok=write("message.ini","[Init]\nLeft=24\nTop=16\nWidth=540\nHeight=40\nFont=18\n")&&ok;
    ok=write("local-a.ini","[Init]\nLeft=24\nTop=64\nWidth=540\nHeight=30\nFont=27\nNormalColor=0xFF229944\n")&&ok;
    ok=write("local-b.ini","[Init]\nLeft=24\nTop=100\nWidth=540\nHeight=30\nFont=23\nNormalColor=0xFF994422\n")&&ok;
    ok=write("btnA.ini","[Init]\nFont=11\nNormalColor=0xFFFF0000\n")&&ok;
    auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));
    auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer) return false;
    auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
    GamepadEssentialUITestAccess::setLogicalSize(1280,720);
    {ChooseMenu menu;ok=GamepadEssentialUITestAccess::conversationTemplateStyles(menu)&&ok;}
    if(const char* authored=std::getenv("JXQY_TEST_CONVERSATION_AUTHORED_COLLECTION"))
    {
        const auto collection=std::filesystem::u8path(authored);
        std::ifstream matrix(collection/"conversation-matrix.tsv");std::string row;int groups=0;
        const bool oldTheme=Config::useQingyuUi;
        const auto active=state/"authored-state";std::filesystem::create_directories(active);
        const char* artifacts=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
        std::ofstream metrics;if(artifacts) {std::filesystem::create_directories(std::filesystem::u8path(artifacts));metrics.open(std::filesystem::u8path(artifacts)/"authored-conversation.tsv");}
        while(std::getline(matrix,row))
        {
            std::istringstream input(row);std::string packName,page,theme,entry,reference;
            if(!std::getline(input,packName,'\t')||!std::getline(input,page,'\t')||!std::getline(input,theme,'\t')||!std::getline(input,entry,'\t')||!std::getline(input,reference,'\t')) {ok=false;continue;}
            const auto pack=std::filesystem::u8path(packName);
            std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(profile)),{});
            ResourceManifest identity;identity.loadFromBuffer(bytes.data(),static_cast<int>(bytes.size()));
            const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,identity.id);
            if(!check(resolved.succeeded(),"resolve authored conversation package through production catalog")) {ok=false;continue;}
            const auto& selection=resolved.selection;ResourceManagerPolicyTestAccess manifest(selection.activeManifest);
            std::vector<std::string> ui,content;
            if(selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
            for(const auto& root:selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
            if(!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
            for(const auto& root:selection.orderedContentRoots) content.push_back(root.root.u8string());
            File::setActiveResourceRoot(active.u8string());File::setSharedApplicationRootForTests(active.u8string());
            File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
            Config::useQingyuUi=theme=="qingyu";BaseComponent().tryCleanRes();
            {
                GameManager game;game.global.applyResourceManifestFeatures(selection.activeManifest);game.global.loadUiSettings();
                std::shared_ptr<ConfigDrivenPanel> owner=page=="choose"?std::static_pointer_cast<ConfigDrivenPanel>(std::make_shared<ChooseMenu>()):std::static_pointer_cast<ConfigDrivenPanel>(std::make_shared<Dialog>());
                const std::string role=page=="choose"?"selectA":"label";bool found=false;
                for(const auto& definition:owner->getComponentDefinitions()) if(definition.name==role)
                {
                    std::error_code error;found=definition.file==reference&&std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(definition.file)),pack/std::filesystem::u8path(reference),error)&&!error;
                }
                ok=check(found,"runtime loads the exact production editor local component reference")&&ok;
                for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
                {
                    const auto name="conversation-"+std::to_string(groups)+"-"+page+"-"+std::to_string(viewport.x)+"x"+std::to_string(viewport.y)+".png";
                    const auto image=artifacts?(std::filesystem::u8path(artifacts)/name).u8string():"";
                    // JXQY2 scripts supply portrait filenames, while the other families use headfile indices.
                    const std::string directPortrait=selection.activeManifest.uiProfile=="JXQY2"?u8"南宫飞云.mpc":"";
                    const bool frame=GamepadEssentialUITestAccess::authoredConversationState(*owner,page=="choose",viewport.x,viewport.y,image,directPortrait);
                    ok=frame&&ok;if(metrics) metrics<<packName<<'\t'<<page<<'\t'<<theme<<'\t'<<viewport.x<<'\t'<<viewport.y<<'\t'<<owner->rect.x<<'\t'<<owner->rect.y<<'\t'<<owner->rect.w<<'\t'<<owner->rect.h<<'\t'<<frame<<'\n';
                }
            }
            ++groups;
        }
        ok=check(groups==14,"three families and both themes plus multilayer products all reach the real runtime")&&ok;
        Config::useQingyuUi=oldTheme;File::setSharedApplicationRootForTests("");
    }
    GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);
    GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);File::setActiveResourceRoot(oldRoot);
    File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});std::filesystem::remove_all(state);
    return ok;
}


bool runAuthoredNpcInfoTests(const char* suite)
{
    const char* input = std::getenv("JXQY_TEST_NPC_INFO_AUTHORED_COLLECTION");
    if (!input) return true;
    const bool initializeTtf = TTF_WasInit() == 0;
    if (!SDL_Init(0) || (initializeTtf && !TTF_Init())) return false;
    const auto collection = std::filesystem::u8path(input);
    const auto state = makeUniqueTestDirectory("jxqy-npc-info-authored");
    std::filesystem::create_directories(state);
    const auto oldRoot = File::getActiveResourceRoot(), oldCollection = File::getAssetsCollectionRoot();
    const bool oldTheme = Config::useQingyuUi;
    auto* engine = Engine::getInstance(); int oldWidth = 0, oldHeight = 0;
    engine->getWindowSize(oldWidth, oldHeight);
    engine->setFontName((collection / "engine/font/font.ttf").u8string());
    auto surface = make_shared_surface(SDL_CreateSurface(1280, 720, SDL_PIXELFORMAT_ARGB8888));
    auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
    if (!renderer) return false;
    auto* previous = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
    const char* output = std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
    const auto artifacts = output ? std::filesystem::u8path(output) / (std::string("npc-info-") + suite) : std::filesystem::path();
    std::ofstream metrics;
    if (output) { std::filesystem::create_directories(artifacts); metrics.open(artifacts / "npc-info-runtime.tsv"); }
    std::ifstream matrix(collection / "npc-info-matrix.tsv"); std::string row;
    bool ok = true; int groups = 0, frames = 0;
    const auto verify = [&](bool condition, const std::string& message)
    { ok = check(condition, "U3-B6 " + message) && ok; };
    const auto capture = [&]() { return make_shared_surface(SDL_RenderReadPixels(renderer, nullptr)); };
    const auto equal = [](const _shared_surface& a, const _shared_surface& b)
    {
        if (!a || !b || a->format != b->format || a->w != b->w || a->h != b->h) return false;
        for (int y = 0; y < a->h; ++y)
            if (std::memcmp(static_cast<const char*>(a->pixels) + y * a->pitch,
                static_cast<const char*>(b->pixels) + y * b->pitch, a->w * SDL_BYTESPERPIXEL(a->format)) != 0) return false;
        return true;
    };
    while (std::getline(matrix, row))
    {
        std::istringstream fields(row); std::vector<std::string> values; std::string value;
        while (std::getline(fields, value, '\t')) values.push_back(value);
        if (values.size() != 7) { verify(false, "authored matrix has seven fields"); continue; }
        const auto pack = std::filesystem::u8path(values[0]);
        std::ifstream profile(pack / "game_profile.ini", std::ios::binary);
        const std::string data((std::istreambuf_iterator<char>(profile)), {});
        ResourceManifest manifest; manifest.loadFromBuffer(data.data(), static_cast<int>(data.size()));
        const auto resolved = RuntimeResource::resolveExactResourceSelection(collection, manifest.id);
        if (!resolved.succeeded()) { verify(false, "resolve authored NPC package " + manifest.id); continue; }
        const auto& selection = resolved.selection; ResourceManagerPolicyTestAccess scope(selection.activeManifest);
        std::vector<std::string> ui, content;
        if (selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for (const auto& root : selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
        if (!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for (const auto& root : selection.orderedContentRoots) content.push_back(root.root.u8string());
        File::setActiveResourceRoot(state.u8string()); File::setSharedApplicationRootForTests(state.u8string());
        File::setAssetsCollectionRoot(collection.u8string()); File::setResourceFallbackRoots(content);
        File::setUiResourceFallbackRoots(ui, true, selection.commonResourceRoot.u8string());
        Config::useQingyuUi = values[3] == "qingyu"; BaseComponent().tryCleanRes();
        std::error_code error;
        const auto actualSource = std::filesystem::u8path(File::getAssetsName("ini/ui/npcinfo/window.ini"));
        verify(std::filesystem::equivalent(actualSource, std::filesystem::u8path(values[5]), error) && !error,
            "runtime selects the exact editor-saved single file");
        std::string settingsText = values[4]; std::replace(settingsText.begin(), settingsText.end(), ',', ' ');
        std::istringstream settingsStream(settingsText); std::array<int, 4> settings{};
        for (auto& setting : settings) settingsStream >> setting;
        GamepadEssentialUITestAccess::setLogicalSize(640, 480);
        {
            GameManager game; configureGameManager(game, selection.activeManifest); game.menu->init();
            auto panel = game.menu->npcInfoPanel;
            verify(panel && GamepadEssentialUITestAccess::targetLifeBarSettings(*panel) == settings,
                "actual MenuController constructs NpcInfoPanel with the four authored values");
            if (!panel) continue;
            // Isolate the passive overlay; auxiliary NPC state is not a player target-selection test.
            std::function<void(Element&)> hide = [&](Element& owner)
            { for (const auto& child : owner.children) { child->visible = false; hide(*child); } };
            hide(*game.menu); panel->visible = true;
            auto selected = std::make_shared<NPC>(), later = std::make_shared<NPC>();
            SceneFixtureMembers::replace(*game.npcManager, {selected, later});
            std::istringstream rectangles(values[6]); int viewportIndex = 0;
            for (const Point viewport : {Point{640,480}, Point{1280,720}, Point{960,540}, Point{641,481}})
            {
                std::string rectangle; std::getline(rectangles, rectangle, ';'); std::replace(rectangle.begin(), rectangle.end(), ',', ' ');
                std::istringstream numbers(rectangle); Rect bar{}; numbers >> bar.x >> bar.y >> bar.w >> bar.h;
                GamepadEssentialUITestAccess::setLogicalSize(viewport.x, viewport.y);
                GamepadEssentialUITestAccess::resizeElementTree(*game.menu, viewport.x, viewport.y);
                verify(game.menu->npcInfoPanel == panel, "viewport change retains the same loaded instance");
                for (int sample = 0; sample < 15; ++sample)
                {
                    setNpcInfoFriendlyTargetForTests(*game.controller, nullptr);
                    selected->kind = nkBattle; selected->relation = nrHostile; selected->selecting = true;
                    selected->npcName = u8"目标名称（样例）"; selected->showName.clear();
                    selected->lifeMax = 100; selected->equipmentAttributes.lifeMax = 0;
                    selected->life = 50; selected->displayLifePercent = 0.75f;
                    later->kind = nkBattle; later->selecting = true; later->npcName = "must not win";
                    game.player->selecting = false; game.global.data.PartnerCombat = false;
                    NPC* expected = selected.get(); bool draw = true;
                    if (sample == 1) selected->relation = nrFriendly;
                    if (sample == 2) { selected->relation = nrNeutral; draw = false; }
                    if (sample == 3) { selected->life = 100; selected->displayLifePercent = 1; }
                    if (sample == 4) selected->life = 0;
                    if (sample == 5) selected->npcName.clear();
                    if (sample == 6) { selected->lifeMax = 0; draw = false; }
                    if (sample == 7) { selected->selecting = later->selecting = false; draw = false; }
                    if (sample == 8) selected->life = -10;
                    if (sample == 9) { selected->life = 160; selected->displayLifePercent = 1; }
                    if (sample == 10) { selected->kind = nkNormal; draw = false; }
                    if (sample == 11) { selected->kind = nkPartner; draw = false; }
                    if (sample == 12) { selected->kind = nkPartner; game.global.data.PartnerCombat = true; }
                    if (sample >= 13)
                    {
                        expected = game.player.get(); expected->npcName = u8"玩家目标"; expected->showName.clear();
                        expected->lifeMax = 100; expected->equipmentAttributes.lifeMax = 0; expected->life = 50;
                        game.player->info.lifeMax = 100;
                        expected->displayLifePercent = 0.75f; expected->relation = nrFriendly; expected->kind = nkBattle;
                        if (sample == 13) { selected->selecting = later->selecting = false; expected->selecting = true; }
                        else
                        {
                            setNpcInfoFriendlyTargetForTests(*game.controller, game.player);
                            if (game.global.feature.allowFriendlyMagicTargets)
                                verify(game.controller->getFriendlyMagicTarget() == game.player,
                                    "friendly support target precedes selecting NPCs");
                            else
                            {
                                expected = selected.get();
                                verify(!game.controller->getFriendlyMagicTarget(),
                                    "base profiles keep the ordinary selected NPC");
                            }
                        }
                    }
                    verify(!draw || expected->getLifeMax() == 100, "auxiliary life fixture uses the actual NPC/Player index domain");
                    engine->renderClear(9, 17, 25, 255);
                    GamepadEssentialUITestAccess::drawNpcInfo(*panel); const auto actual = capture();
                    engine->renderClear(9, 17, 25, 255);
                    int textX = -1, textY = -1, textWidth = 0, textHeight = 0;
                    if (draw)
                    {
                        const float fraction = std::clamp(float(expected->life) / 100.0f, 0.0f, 1.0f);
                        const int fillWidth = int(bar.w * fraction);
                        const int lagWidth = expected->displayLifePercent > fraction ? int(bar.w * expected->displayLifePercent) - fillWidth : 0;
                        const auto current = expected->relation == nrHostile ? std::array<int,3>{163,18,21}
                            : expected->relation == nrFriendly ? std::array<int,3>{16,165,28} : std::array<int,3>{40,30,245};
                        const auto lag = expected->relation == nrHostile ? std::array<int,3>{255,120,140}
                            : expected->relation == nrFriendly ? std::array<int,3>{140,255,120} : std::array<int,3>{140,140,255};
                        // Position comes from the editor's exported rectangle, never from the panel's private formula.
                        engine->fillRect(bar.x, bar.y, bar.w, bar.h, 0, 0, 0, 180);
                        if (lagWidth > 0) engine->fillRect(bar.x + fillWidth, bar.y, lagWidth, bar.h, lag[0], lag[1], lag[2], 160);
                        if (fillWidth > 0) engine->fillRect(bar.x, bar.y, fillWidth, bar.h, current[0], current[1], current[2], 230);
                        if (!expected->getDisplayName().empty())
                        {
                            auto name = engine->createText(expected->getDisplayName(), 12, 0xD0FFFFFF);
                            verify(bool(name), "real runtime font renders the non-ASCII target name");
                            if (name)
                            {
                                engine->getImageSize(name, textWidth, textHeight);
                                textX = viewport.x / 2 - textWidth / 2; textY = bar.y + (bar.h - textHeight) / 2;
                                engine->drawImage(name, textX, textY);
                            }
                        }
                    }
                    const bool pixels = equal(actual, capture());
                    verify(pixels, values[2] + " sample=" + std::to_string(sample) + " viewport=" + std::to_string(viewport.x)
                        + " real onDraw frame matches authored geometry, fill/lag, name and visibility oracle");
                    if (metrics) metrics << values[2] << '\t' << values[3] << '\t' << actualSource.u8string() << '\t'
                        << viewport.x << ',' << viewport.y << '\t' << sample << '\t' << rectangle << '\t'
                        << textX << ',' << textY << ',' << textWidth << ',' << textHeight << '\t' << pixels << '\n';
                    if (output && (sample == 0 || sample == 14 || !pixels))
                        verify(SDL_SavePNG(actual.get(), (artifacts / (values[2] + "-" + std::to_string(viewport.x)
                            + "-" + std::to_string(sample) + ".png")).u8string().c_str()), "save representative or failed software frame");
                    ++frames;
                }
                verify(GamepadEssentialUITestAccess::npcInfoPointerPassThrough(panel, bar),
                    "real queued mouse/touch press-release reaches lower probe while NPC overlay stays passive");
                ++viewportIndex;
            }
        }
        ++groups;
    }
    verify(groups == 6 && frames == 360, "six physical editor products cover four viewports and fifteen runtime states");
    std::cout << "NPC_INFO_AUTHORED suite=" << suite << " groups=" << groups << " frames=" << frames << " result=" << ok << std::endl;
    GamepadEssentialUITestAccess::exchangeRenderer(previous); SDL_DestroyRenderer(renderer);
    GamepadEssentialUITestAccess::setLogicalSize(oldWidth, oldHeight);
    File::setActiveResourceRoot(oldRoot); File::setAssetsCollectionRoot(oldCollection); File::setSharedApplicationRootForTests("");
    File::setResourceFallbackRoots({}); File::setUiResourceFallbackRoots({}); Config::useQingyuUi = oldTheme;
    engine->setFontName((collection / "engine/font/font.ttf").u8string());
    std::filesystem::remove_all(state); if (initializeTtf) TTF_Quit();
    return ok;
}

bool runAuthoredHudTests(const char* suite)
{
    const char* input=std::getenv("JXQY_TEST_HUD_AUTHORED_COLLECTION");if(!input) return true;
    const bool initializeTtf=TTF_WasInit()==0;if(!SDL_Init(0)||(initializeTtf&&!TTF_Init())) return false;
    const auto collection=std::filesystem::u8path(input),state=makeUniqueTestDirectory("jxqy-hud-authored");std::filesystem::create_directories(state);
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();const bool oldTheme=Config::useQingyuUi;
    auto* engine=Engine::getInstance();int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);engine->setFontName((collection/"engine/font/font.ttf").u8string());
    auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer) return false;auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
    const char* output=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");const auto artifacts=output?std::filesystem::u8path(output)/(std::string("hud-")+suite):std::filesystem::path();
    std::ofstream metrics;if(output) {std::filesystem::create_directories(artifacts);metrics.open(artifacts/"hud-runtime.tsv");}
    std::ostringstream unused;std::ostream& log=metrics?static_cast<std::ostream&>(metrics):unused;
    std::ifstream matrix(collection/"hud-matrix.tsv");std::string row;bool ok=true;int groups=0;
    while(std::getline(matrix,row))
    {
        std::istringstream fields(row);std::vector<std::string> values;std::string value;while(std::getline(fields,value,'\t')) values.push_back(value);
        if(values.size()!=8) {ok=false;continue;}
        const auto pack=std::filesystem::u8path(values[0]);const auto page=values[1];
        std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string data((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(data.data(),static_cast<int>(data.size()));const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!check(resolved.succeeded(),"resolve production HUD package")) {ok=false;continue;}
        const auto& selection=resolved.selection;ResourceManagerPolicyTestAccess scope(selection.activeManifest);std::vector<std::string> ui,content;
        if(selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& path:selection.orderedUiFallbackRoots) ui.push_back(path.u8string());
        if(!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& path:selection.orderedContentRoots) content.push_back(path.root.u8string());
        File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());File::setAssetsCollectionRoot(collection.u8string());
        File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());Config::useQingyuUi=values[2]=="qingyu";BaseComponent().tryCleanRes();
        GamepadEssentialUITestAccess::setLogicalSize(640,480);
        {
            GameManager game;configureGameManager(game,selection.activeManifest);game.menu->init();
            ok=check(bool(game.menu->topMenu)==game.global.feature.topButtonsLayout,"actual MenuController top instance uses final feature closure")&&ok;
            const auto column=game.menu->columnMenu?game.menu->columnMenu:game.menu->bottomMenu->columnMenu;
            ok=check(column&&(values[7]=="independent"?bool(game.menu->columnMenu):bool(game.menu->bottomMenu->columnMenu)),"actual dynamic ColumnMenu host agrees with production editor context")&&ok;
            std::shared_ptr<ConfigDrivenPanel> owner=page=="top"?std::static_pointer_cast<ConfigDrivenPanel>(game.menu->topMenu):page=="bottom"?std::static_pointer_cast<ConfigDrivenPanel>(game.menu->bottomMenu):std::static_pointer_cast<ConfigDrivenPanel>(column);
            if(!owner) {ok=false;continue;}
            const std::string role=page=="bottom"?"goodsItem1":page=="top"?"goodsBtn":"columnLife";bool exact=false;
            for(const auto& definition:owner->getComponentDefinitions()) if(definition.name==role)
            {std::error_code error;exact=definition.file==values[3]&&std::filesystem::equivalent(pack/std::filesystem::u8path(values[3]),std::filesystem::u8path(File::getAssetsName(values[3])),error)&&!error;}
            ok=check(exact,"actual HUD component resolves the exact editor-generated physical reference")&&ok;
            std::istringstream rectangles(values[6]);int index=0;
            for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
            {
                std::string rectangle;std::getline(rectangles,rectangle,';');std::replace(rectangle.begin(),rectangle.end(),',',' ');std::istringstream numbers(rectangle);Rect expected{};numbers>>expected.x>>expected.y>>expected.w>>expected.h;
                const auto artifact=output?(artifacts/("hud-"+std::to_string(groups)+"-"+page+"-"+std::to_string(index)+".png")).u8string():std::string();
                log<<pack.filename().u8string()<<'\t'<<values[2]<<'\t'<<values[7]<<'\t';
                ok=GamepadEssentialUITestAccess::authoredHudState(game,owner,page,viewport.x,viewport.y,std::stoi(values[4]),std::stoi(values[5]),expected,artifact,log)&&ok;++index;
            }
        }
        ++groups;
    }
    ok=check(groups==11,"eleven authored family/theme HUD page products reach real MenuController instances")&&ok;
    GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);
    File::setActiveResourceRoot(oldRoot);File::setAssetsCollectionRoot(oldCollection);File::setSharedApplicationRootForTests("");File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});Config::useQingyuUi=oldTheme;
    // Font cache must be closed while SDL_ttf is alive, before a caller quits it.
    engine->setFontName((collection/"engine/font/font.ttf").u8string());
    std::filesystem::remove_all(state);if(initializeTtf) TTF_Quit();return ok;
}

bool runAuthoredSystemNoticeTests(const char* suite)
{
    const char* input=std::getenv("JXQY_TEST_NOTICE_AUTHORED_COLLECTION");if(!input) return true;
    const bool initializeTtf=TTF_WasInit()==0;
    if(!SDL_Init(0)||(initializeTtf&&!TTF_Init())) return false;
    const auto collection=std::filesystem::u8path(input);
    const auto assets=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    const auto state=makeUniqueTestDirectory("jxqy-notice-authored");std::filesystem::create_directories(state);
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();
    auto* engine=Engine::getInstance();int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);
    auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer) {std::filesystem::remove_all(state);if(initializeTtf) TTF_Quit();return false;}
    auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
    const char* artifactRoot=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
    const auto artifactDirectory=artifactRoot?(std::filesystem::u8path(artifactRoot)/(std::string("notices-")+suite)).u8string():std::string();
    const char* artifacts=artifactDirectory.empty()?nullptr:artifactDirectory.c_str();std::ofstream metrics;
    if(artifacts) {std::filesystem::create_directories(std::filesystem::u8path(artifacts));metrics.open(std::filesystem::u8path(artifacts)/"authored-notices.tsv");}
    std::ostringstream unused;std::ostream& output=metrics?static_cast<std::ostream&>(metrics):unused;
    bool ok=true;int groups=0;std::ifstream matrix(collection/"notice-matrix.tsv");std::string row;
    while(std::getline(matrix,row))
    {
        std::istringstream fields(row);std::string packName,page,reference,font,customText;
        if(!std::getline(fields,packName,'\t')||!std::getline(fields,page,'\t')||!std::getline(fields,reference,'\t')||!std::getline(fields,font,'\t')||!std::getline(fields,customText)) {ok=false;continue;}
        const auto pack=std::filesystem::u8path(packName);std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(bytes.data(),static_cast<int>(bytes.size()));const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!check(resolved.succeeded(),"resolve production notice author package")) {ok=false;continue;}
        const auto& selection=resolved.selection;ResourceManagerPolicyTestAccess scope(selection.activeManifest);std::vector<std::string> ui,content;
        if(selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
        if(!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedContentRoots) content.push_back(root.root.u8string());
        File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        File::setAssetsCollectionRoot(collection.u8string());BaseComponent().tryCleanRes();
        const bool script=page=="scriptmessages",custom=customText=="1",client=custom&&script&&pack.filename()=="notice-inherited",positioned=custom&&script&&pack.filename()=="notice-local";
        INIReader menu(SystemNoticeLayout::menuFile(script));std::error_code error;
        ok=check(menu.Get("component1","file","")==reference&&std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(reference)),pack/std::filesystem::u8path(reference),error)&&!error,"runtime resolves the exact editor-generated notice role and physical file")&&ok;
        std::unique_ptr<char[]> expectedFont;int fontBytes=0;
        const bool activeFont=File::readActiveResourceFile("font/font.ttf",expectedFont,fontBytes,32*1024*1024);
        const bool bundledFont=activeFont||File::readBundledApplicationFile("engine/font/font.ttf",expectedFont,fontBytes,32*1024*1024);
        {
            auto notice=std::make_shared<SystemNotice>(script?SystemNotice::Mode::ScriptMessages:SystemNotice::Mode::SingleNotice);
            ok=check(bundledFont&&GamepadEssentialUITestAccess::noticeFontEquals(*notice,std::string(expectedFont.get(),fontBytes)),"notice font bytes equal the existing active-then-bundled route")&&ok;
            output<<pack.filename().u8string()<<'\t'<<page<<'\t'<<(activeFont?"active-font":"bundled-font")<<'\t'<<fontBytes<<'\n';
            for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540},Point{240,260}})
            {
                const auto name="notice-authored-"+std::to_string(groups)+"-"+std::to_string(viewport.x)+"x"+std::to_string(viewport.y)+".png";
                const auto artifact=artifacts?(std::filesystem::u8path(artifacts)/name).u8string():"";
                ok=GamepadEssentialUITestAccess::authoredNoticeState(notice,script,std::stoi(font),custom,client,positioned,viewport.x,viewport.y,artifact,output)&&ok;
            }
            ok=check(GamepadEssentialUITestAccess::noticeLifetimes(*notice,script),"authored display keeps replacement, independent deadlines, rollback, capacity15 and dismiss semantics")&&ok;
        }
        if(custom&&!script&&pack.filename()=="notice-inherited")
        {
            ok=check(GameManager::getInstance()==nullptr,"authored Title test has no GameManager")&&ok;
            GamepadEssentialUITestAccess::setLogicalSize(1280,720);Title title(true);title.init();
            ok=check(title.getComponentByName<Button>("initBtn")!=nullptr,"Title uses its actual isolated aggregate and controls, not a missing-page shell")&&ok;
            auto notice=GamepadEssentialUITestAccess::titleSystemNotice(title);
            ok=check(notice&&GamepadEssentialUITestAccess::titleDrawsChildAfterComposition(title,notice),"Title mounts its actual notice after aspect-fit composition")&&ok;
            if(notice)
            {
                ok=GamepadEssentialUITestAccess::authoredNoticeState(notice,false,std::stoi(font),true,false,false,1280,720,artifacts?(std::filesystem::u8path(artifacts)/"notice-title.png").u8string():"",output)&&ok;
                notice->showMessage(u8"首页通知",60000);engine->renderClear(0,0,0,255);title.drawAll();
                auto composed=make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));
                notice->visible=false;engine->renderClear(0,0,0,255);title.drawAll();notice->visible=true;GamepadEssentialUITestAccess::drawNoticeOnly(*notice);
                auto direct=make_shared_surface(SDL_RenderReadPixels(renderer,nullptr));
                ok=check(composed&&direct&&composed->pitch==direct->pitch&&composed->h==direct->h&&
                    std::memcmp(composed->pixels,direct->pixels,static_cast<std::size_t>(direct->pitch)*direct->h)==0,
                    "actual Title composition draws the authored notice exactly once in viewport coordinates without GameManager")&&ok;
                if(artifacts&&composed) ok=check(IMG_SavePNG(composed.get(),(std::filesystem::u8path(artifacts)/"notice-title-composed.png").u8string().c_str()),"save real authored Title composition")&&ok;
            }
        }
        ++groups;
    }
    ok=check(groups==6,"six final default, inherited and locally-shared editor products reach actual SystemNotice")&&ok;
    // Exercise font ownership/fallback without changing any authored INI or the normal routing implementation.
    File::setActiveResourceRoot(state.u8string());File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});File::setAssetsCollectionRoot(state.u8string());
    std::filesystem::create_directories(state/"engine/font");std::filesystem::copy_file(assets/"engine/font/font.ttf",state/"engine/font/font.ttf");
    {
        std::ifstream fontFile(state/"engine/font/font.ttf",std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(fontFile)),{});fontFile.close();
        SystemNotice fallback;ok=check(GamepadEssentialUITestAccess::noticeFontEquals(fallback,bytes),"missing active font uses actual bundled bytes")&&ok;
        std::filesystem::create_directories(state/"font");const auto activeBytes=bytes+"B3-FONT-PREFERENCE";
        {std::ofstream fontFile(state/"font/font.ttf",std::ios::binary);fontFile.write(activeBytes.data(),activeBytes.size());}
        SystemNotice active;ok=check(GamepadEssentialUITestAccess::noticeFontEquals(active,activeBytes),"valid active font takes precedence over different bundled bytes")&&ok;
        std::filesystem::remove(state/"engine/font/font.ttf");std::filesystem::remove(state/"font/font.ttf");
        active.showMessage(u8"字体所有权",60000);ok=check(active.hasFont()&&GamepadEssentialUITestAccess::noticeHasText(active),"active notice owns and renders its loaded font after source removal")&&ok;
        SystemNotice missing;missing.showMessage("NO-FONT",60000);ok=check(!missing.hasFont()&&missing.visible&&!GamepadEssentialUITestAccess::noticeHasText(missing),"missing both fonts preserves the passive notice without a text texture")&&ok;
    }
    GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);
    File::setAssetsCollectionRoot(oldCollection);File::setActiveResourceRoot(oldRoot);File::setSharedApplicationRootForTests("");File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});std::filesystem::remove_all(state);
    if(initializeTtf) TTF_Quit();
    return ok;
}

bool runSystemNoticeDisplayTests()
{
    const auto assets=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    const auto state=makeUniqueTestDirectory("jxqy-notice-display");std::filesystem::create_directories(state/"font");
    std::filesystem::copy_file(assets/"engine/font/font.ttf",state/"font/font.ttf");
    const auto oldRoot=File::getActiveResourceRoot();File::setActiveResourceRoot(state.u8string());File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});
    auto* engine=Engine::getInstance();int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);
    auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer) return false;auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
    const char* artifacts=std::getenv("JXQY_TEST_NOTICE_DEFAULT_DIRECTORY");bool ok=true;
    if(artifacts) std::filesystem::create_directories(std::filesystem::u8path(artifacts));
    {
        SystemNotice single;SystemNotice stack(SystemNotice::Mode::ScriptMessages);
        ok=check(single.hasFont()&&stack.hasFont(),"notice baseline uses the active resource font")&&ok;
        for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540},Point{240,260}})
        {
            GamepadEssentialUITestAccess::setLogicalSize(viewport.x,viewport.y);GamepadEssentialUITestAccess::resizeElementTree(single,viewport.x,viewport.y);GamepadEssentialUITestAccess::resizeElementTree(stack,viewport.x,viewport.y);
            const int available=std::max(1,viewport.x-32),width=std::min(720,available),bottom=std::max(1,viewport.y-110),top=std::min(bottom-1,104);
            ok=check(single.rect.x==std::max(0,(viewport.x-width)/2)&&single.rect.y==20&&single.rect.w==width&&single.rect.h==72,"legacy single notice default rectangle")&&ok;
            ok=check(stack.rect.x==std::min(16,std::max(0,viewport.x-1))&&stack.rect.w==available&&stack.rect.h==std::min(15*21,bottom-top)&&stack.rect.y+stack.rect.h==bottom,"legacy script message default rectangle")&&ok;
            for(const bool colored:{false,true})
            {
                single.showMessage(colored?u8"系统：<color=Red>红色提示<color=Default>默认文字":u8"系统：这是一条用于核对换行与居中的中文系统通知。",60000);
                stack.dismiss();stack.showMessage(colored?u8"<color=Red>红色消息未闭合":u8"第一条脚本消息",60000);
                stack.showMessage(u8"第二条不同期限的脚本消息，正文足够长以核对换行和小视口的可见末行。",120000);stack.showMessage("DEFAULT-LAST",90000);
                for(const auto& item:std::vector<std::pair<const char*,SystemNotice*>>{{"single",&single},{"script",&stack}})
                {
                    engine->renderClear(0,0,0,255);item.second->drawAll();SDL_Rect crop{0,0,viewport.x,viewport.y};
                    auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,&crop));ok=check(pixels!=nullptr,"read actual notice software pixels")&&ok;
                    if(artifacts&&pixels)
                    {
                        const auto name=std::string("notice-default-")+item.first+"-"+std::to_string(viewport.x)+"x"+std::to_string(viewport.y)+(colored?"-color.png":"-plain.png");
                        ok=check(IMG_SavePNG(pixels.get(),(std::filesystem::u8path(artifacts)/name).u8string().c_str()),"save notice baseline pixels")&&ok;
                    }
                }
            }
        }
    }
    GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);
    File::setActiveResourceRoot(oldRoot);File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});std::filesystem::remove_all(state);
    return runAuthoredSystemNoticeTests("text")&&ok;
}

bool runAuthoredPassiveTests()
{
    const char* input=std::getenv("JXQY_TEST_PASSIVE_AUTHORED_COLLECTION");if(!input) return true;
    const auto collection=std::filesystem::u8path(input);
    const auto assets=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    const auto state=makeUniqueTestDirectory("jxqy-passive-authored");std::filesystem::create_directories(state);
    auto* engine=Engine::getInstance();const auto oldRoot=File::getActiveResourceRoot();const bool oldTheme=Config::useQingyuUi;
    int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);
    engine->setFontName((assets/"engine/font/font.ttf").u8string());
    auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
    if(!renderer) return false;auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
    const char* artifacts=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");std::ofstream metrics;
    if(artifacts) {std::filesystem::create_directories(std::filesystem::u8path(artifacts));metrics.open(std::filesystem::u8path(artifacts)/"authored-passive.tsv");}
    std::ifstream matrix(collection/"passive-matrix.tsv");std::string row;int groups=0;bool ok=true;
    while(std::getline(matrix,row))
    {
        std::istringstream fields(row);std::string packName,page,theme,reference;
        if(!std::getline(fields,packName,'\t')||!std::getline(fields,page,'\t')||!std::getline(fields,theme,'\t')||!std::getline(fields,reference,'\t')) {ok=false;continue;}
        const auto pack=std::filesystem::u8path(packName);std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(bytes.data(),static_cast<int>(bytes.size()));const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!check(resolved.succeeded(),"resolve production passive author package")) {ok=false;continue;}
        const auto& selection=resolved.selection;ResourceManagerPolicyTestAccess scope(selection.activeManifest);std::vector<std::string> ui,content;
        if(selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedUiFallbackRoots) ui.push_back(root.u8string());
        if(!selection.preferLocalUi) ui.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedContentRoots) content.push_back(root.root.u8string());
        File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());File::setResourceFallbackRoots(content);File::setUiResourceFallbackRoots(ui,true,selection.commonResourceRoot.u8string());
        Config::useQingyuUi=theme=="qingyu";BaseComponent().tryCleanRes();
        {
            GameManager game;game.global.applyResourceManifestFeatures(selection.activeManifest);game.global.loadUiSettings();
            ok=check(game.global.feature.qingyuUi==(theme=="qingyu"),"authored passive theme is actually enabled, not a mislabeled original fallback")&&ok;
            game.menu->bottomMenu=std::make_shared<BottomMenu>();game.menu->timerMenu=std::make_shared<TimerMenu>();
            auto owner=page=="message"?std::static_pointer_cast<ConfigDrivenPanel>(std::make_shared<MsgBox>()):std::static_pointer_cast<ConfigDrivenPanel>(game.menu->timerMenu);
            bool exact=false;for(const auto& component:owner->getComponentDefinitions()) if(component.name==(page=="message"?"label":"timeLabel"))
            {std::error_code error;exact=component.file==reference&&std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(reference)),pack/std::filesystem::u8path(reference),error)&&!error;}
            ok=check(exact,"runtime loads exact editor-generated passive role reference")&&ok;
            for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
            {
                const auto name="passive-"+std::to_string(groups)+"-"+page+"-"+std::to_string(viewport.x)+"x"+std::to_string(viewport.y)+".png";
                const auto artifact=artifacts?(std::filesystem::u8path(artifacts)/name).u8string():"";
                ok=GamepadEssentialUITestAccess::authoredPassiveState(game,owner,page=="message",viewport.x,viewport.y,artifact,metrics?&metrics:nullptr,pack.filename().u8string())&&ok;
            }
        }
        ++groups;
    }
    ok=check(groups==14,"all available family/theme, layered and nonoverlap authored passive cases")&&ok;
    GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);
    Config::useQingyuUi=oldTheme;File::setActiveResourceRoot(oldRoot);File::setSharedApplicationRootForTests("");File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});
    std::filesystem::remove_all(state);return ok;
}
bool runAuthoredTitleTeamTests()
{
    auto* engine=Engine::getInstance();
    const auto assets=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"assets";
    const auto state=makeUniqueTestDirectory("jxqy-titleteam-state"); std::filesystem::create_directories(state);
    const auto oldRoot=File::getActiveResourceRoot(); int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);
    engine->setFontName((assets/"engine/font/font.ttf").u8string());
    bool ok=true;
    const char* artifactRoot=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");
    if(artifactRoot) std::filesystem::create_directories(std::filesystem::u8path(artifactRoot));
    std::string longText=u8"制作名单：布局自动验证\n";
    for(int i=0;i<80;++i) longText+=u8"感谢每一位制作人员和玩家，保留原有滚动与关闭行为。\n";
    longText+="END-MARKER";
    const auto exercise=[&](const std::filesystem::path& pack,const std::string& text,const std::string& name,bool defaults,bool video=false)
    {
        File::setActiveResourceRoot(pack.u8string());File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({},true,"");
        auto surface=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));
        auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
        if(!check(renderer!=nullptr,"TitleTeam software renderer")) return false;
        auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
        bool result=true;
        {
        TitleTeam page(video?"team.avi":"",text);
        result=GamepadEssentialUITestAccess::prepareVideoTitleTeam(page);
        const auto editorPreview=pack/"titleteam-preview.txt";
        const bool hasEditorPreview=std::filesystem::is_regular_file(editorPreview);
        if(name!="legacy-text" && name!="invalid-fallback" && name!="partial-combined")
        {
            if(!hasEditorPreview)
                result=check(GamepadEssentialUITestAccess::titleTeamAuthoredStyles(page),"all four production-authored styles reach real TitleTeam fields")&&result;
            std::error_code error;
            result=check(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(TitleTeamLayout::MenuFile)),pack/TitleTeamLayout::MenuFile,error)&&!error,
                "runtime resolves the exact production-authored aggregate")&&result;
        }
        for(const Point viewport:{Point{640,480},Point{1280,720},Point{960,540}})
        {
            const std::string artifact=artifactRoot?(std::filesystem::u8path(artifactRoot)/std::filesystem::u8path(name+"-"+std::to_string(viewport.x)+"x"+std::to_string(viewport.y)+".png")).u8string():"";
            result=GamepadEssentialUITestAccess::titleTeamFrame(page,viewport.x,viewport.y,artifact,defaults)&&result;
            if(hasEditorPreview)
                result=check(GamepadEssentialUITestAccess::titleTeamMatchesEditorPreview(page,viewport.x,viewport.y,editorPreview),
                    "real TitleTeam alClient panel/body/return/hint match the production editor preview at this viewport")&&result;
            result=check(GamepadEssentialUITestAccess::titleTeamCloseHit(page),"pointer hits the currently drawn return rectangle")&&result;
        }
        }
        GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);
        return result;
    };
    ok=exercise(state,longText,"legacy-text",true)&&ok;
    const auto folder=state/"ini/ui/titleteam";std::filesystem::create_directories(folder);
    const auto write=[&](const std::string& name,const std::string& bytes) { std::ofstream stream(folder/name,std::ios::binary);stream<<bytes;return static_cast<bool>(stream); };
    ok=write("titleteam.menu.ini","[menu]\nwindow=ini/ui/titleteam/window.ini\n[component1]\ntype=Label\nname=body\nfile=ini/ui/titleteam/body.ini\n")&&ok;
    ok=write("window.ini","[Init]\nWidth=-2\nHeight=broken\nBackgroundColor=999,-2,7\n")&&ok;
    ok=write("body.ini","[Init]\nFont=-1\nLineGap=-5\nWidth=0\nHeight=-1\nColor=broken\n")&&ok;
    ok=exercise(state,longText,"invalid-fallback",true)&&ok;
    ok=write("window.ini","[Init]\nWidth=420\nHeight=300\nAlign=alRightCenter\nBackgroundColor=20,80,120,170\n")&&ok;
    ok=write("body.ini","[Init]\nFont=30\nLineGap=9\nColor=240,180,90\n")&&ok;
    ok=exercise(state,longText,"partial-combined",false,true)&&ok;
    {
        auto surface=make_shared_surface(SDL_CreateSurface(64,48,SDL_PIXELFORMAT_ARGB8888));
        auto* renderer=surface?SDL_CreateSoftwareRenderer(surface.get()):nullptr;
        if(!check(renderer!=nullptr,"video-only overlay probe renderer")) return false;
        auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
        { TitleTeam video("team.avi","");ok=check(GamepadEssentialUITestAccess::titleTeamVideoDrawsNoText(video),"even an authored text layout cannot overlay a pure video page")&&ok; }
        GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);
    }
    if(const char* authored=std::getenv("JXQY_TEST_TEAM_AUTHORED_COLLECTION"))
    {
        int count=0,previewCount=0;
        for(const auto& directory:std::filesystem::directory_iterator(std::filesystem::u8path(authored)))
        {
            if(!directory.is_directory() || !std::filesystem::exists(directory.path()/TitleTeamLayout::MenuFile)) continue;
            std::ifstream stream(directory.path()/"team.txt",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(stream)),{});
            if(!check(!text.empty(),"authored team content remains in its active pack")) {ok=false;continue;}
            ok=exercise(directory.path(),text,directory.path().filename().u8string(),false)&&ok;++count;
            if(std::filesystem::is_regular_file(directory.path()/"titleteam-preview.txt")) ++previewCount;
        }
        ok=check(count>=3,"production editor products cover three layout families")&&ok;
        ok=check(previewCount==1,"one freshly authored alClient product is compared with its editor preview")&&ok;
    }
    GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);File::setActiveResourceRoot(oldRoot);
    File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});
    std::filesystem::remove_all(state);return ok;
}

bool runAuthoredControllerHelpTests(const char* suite)
{
    const char* input=std::getenv("JXQY_TEST_CONTROLLER_HELP_AUTHORED_COLLECTION");if(!input)return true;
    const bool textSuite=std::string(suite)=="text"||std::string(suite)=="directed";
    const bool lifecycle=std::string(suite)=="lifecycle";
    const auto collection=std::filesystem::u8path(input),state=makeUniqueTestDirectory("jxqy-help-authored");
    std::filesystem::create_directories(state);
    const bool initializeTtf=TTF_WasInit()==0;if(!SDL_Init(0)||(initializeTtf&&!TTF_Init()))return false;
    auto* engine=Engine::getInstance();int oldWidth=0,oldHeight=0;engine->getWindowSize(oldWidth,oldHeight);
    const auto oldRoot=File::getActiveResourceRoot(),oldCollection=File::getAssetsCollectionRoot();const bool oldTheme=Config::useQingyuUi;
    const auto font=(collection/"engine/font/font.ttf").u8string();engine->setFontName(font);
    bool ok=true;int groups=0,frames=0;
    const auto verify=[&](bool value,const std::string& message){ok=check(value,"U3-C3 "+message)&&ok;};
    const char* output=std::getenv("JXQY_TEST_ARTIFACT_DIRECTORY");std::filesystem::path artifacts;
    std::ofstream metrics;if(output){artifacts=std::filesystem::u8path(output)/(std::string("controller-help-")+suite);std::filesystem::create_directories(artifacts);metrics.open(artifacts/"frames.tsv");}
    const auto pixel=[](const _shared_surface& surface,int x,int y,unsigned int color)
    {
        Uint8 r=0,g=0,b=0,a=0;return surface&&SDL_ReadSurfacePixel(surface.get(),x,y,&r,&g,&b,&a)
            &&r==((color>>16)&255)&&g==((color>>8)&255)&&b==(color&255)&&a==((color>>24)&255);
    };
    const auto equal=[](const _shared_surface& a,const _shared_surface& b)
    {
        if(!a||!b||a->w!=b->w||a->h!=b->h)return false;
        for(int y=0;y<a->h;++y)for(int x=0;x<a->w;++x)
        {
            Uint8 ar,ag,ab,aa,br,bg,bb,ba;
            if(!SDL_ReadSurfacePixel(a.get(),x,y,&ar,&ag,&ab,&aa)||!SDL_ReadSurfacePixel(b.get(),x,y,&br,&bg,&bb,&ba)||ar!=br||ag!=bg||ab!=bb||aa!=ba)return false;
        }
        return true;
    };
    ControllerPromptLabelTheme themes[3];
    themes[0]={SDL_GAMEPAD_BUTTON_LABEL_A,SDL_GAMEPAD_BUTTON_LABEL_B,SDL_GAMEPAD_BUTTON_LABEL_X,SDL_GAMEPAD_BUTTON_LABEL_Y};
    themes[1]={SDL_GAMEPAD_BUTTON_LABEL_CROSS,SDL_GAMEPAD_BUTTON_LABEL_CIRCLE,SDL_GAMEPAD_BUTTON_LABEL_SQUARE,SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE};
    themes[2]={SDL_GAMEPAD_BUTTON_LABEL_B,SDL_GAMEPAD_BUTTON_LABEL_A,SDL_GAMEPAD_BUTTON_LABEL_Y,SDL_GAMEPAD_BUTTON_LABEL_X};
    if(!textSuite&&!lifecycle)
    {
        verify(ControllerHelpContent::world().size()==18&&ControllerHelpContent::menu().size()==12,"fixed world18/menu12 retained");
        int labels=0;for(const auto* lines:{&ControllerHelpContent::world(),&ControllerHelpContent::menu()})for(const auto& line:*lines)for(int i=0;i<3;++i)
        {verify(line.previewLabels[i]==ControllerPromptPresenter::controlLabel(line.action,themes[i]),"Qt label sample equals current real Presenter output");++labels;}
        verify(labels==90,"all thirty actions compared in three label themes");
    }
    if(textSuite)
    {
        if(const char* formal=std::getenv("JXQY_TEST_CONTROLLER_HELP_FORMAL_ROOT"))
        {
            std::ifstream ids(collection/"published-scope.json");std::string line;int sourceCount=0;std::ofstream sources;
            if(output)sources.open(artifacts/"actual-published-sources.tsv");
            while(std::getline(ids,line))
            {
                const auto first=line.find('"'),last=line.find('"',first==std::string::npos?0:first+1);if(first==std::string::npos||last==std::string::npos)continue;
                const auto id=line.substr(first+1,last-first-1);const auto selected=RuntimeResource::resolveExactResourceSelection(std::filesystem::u8path(formal),id);
                if(!selected.succeeded()){verify(false,"actual published source resolves: "+id);continue;}
                const auto& value=selected.selection;std::vector<std::string> roots;
                if(value.preferLocalUi)roots.push_back(value.activeResourceRoot.u8string());for(const auto& p:value.orderedUiFallbackRoots)roots.push_back(p.u8string());
                if(!value.preferLocalUi)roots.push_back(value.activeResourceRoot.u8string());
                File::setActiveResourceRoot(state.u8string());File::setUiResourceFallbackRoots(roots,true,value.commonResourceRoot.u8string());
                const auto window=File::getAssetsName(ControllerHelpLayout::File),image=File::getAssetsName(ControllerHelpLayout::DefaultImage);
                for(const char* theme:{"original","qingyu"})
                {
                    verify(!image.empty()&&std::filesystem::is_regular_file(std::filesystem::u8path(image)),"actual published default diagram available "+id);
                    if(sources)sources<<id<<'\t'<<value.activeManifest.uiProfile<<'\t'<<theme<<'\t'<<value.activeResourceRoot.u8string()<<'\t'
                        <<value.preferLocalUi<<'\t'<<(std::filesystem::is_regular_file(std::filesystem::u8path(window))?window:"<runtime-default>")<<'\t'<<image<<'\t'<<value.commonResourceRoot.u8string()
                        <<'\t'<<(value.activeResourceRoot/ControllerHelpLayout::File).u8string()<<'\n';++sourceCount;
                }
            }
            verify(sourceCount==30,"published fifteen packages by two shared themes audited read-only through runtime catalog, no editor recovery");
        }
    }
    std::ifstream matrix(collection/"controller-help-matrix.tsv");std::string row;
    while(std::getline(matrix,row))
    {
        const auto tab=row.find('\t');if(tab==std::string::npos){verify(false,"authored matrix entry");continue;}
        const auto pack=std::filesystem::u8path(row.substr(0,tab));const auto kind=row.substr(tab+1);
        if(!textSuite&&kind!="original")continue;
        std::ifstream profile(pack/"game_profile.ini",std::ios::binary);const std::string raw((std::istreambuf_iterator<char>(profile)),{});
        ResourceManifest manifest;manifest.loadFromBuffer(raw.data(),static_cast<int>(raw.size()));
        const auto resolved=RuntimeResource::resolveExactResourceSelection(collection,manifest.id);
        if(!resolved.succeeded()){verify(false,"resolve actual authored collection");continue;}
        const auto& selection=resolved.selection;ResourceManagerPolicyTestAccess policy(selection.activeManifest);
        std::vector<std::string> roots;if(selection.preferLocalUi)roots.push_back(selection.activeResourceRoot.u8string());
        for(const auto& root:selection.orderedUiFallbackRoots)roots.push_back(root.u8string());if(!selection.preferLocalUi)roots.push_back(selection.activeResourceRoot.u8string());
        File::setAssetsCollectionRoot(collection.u8string());File::setActiveResourceRoot(state.u8string());File::setSharedApplicationRootForTests(state.u8string());
        File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots(roots,true,selection.commonResourceRoot.u8string());Config::useQingyuUi=kind=="qingyu";
        if(kind=="original"||kind=="qingyu")
        {
            std::error_code error;verify(std::filesystem::equivalent(std::filesystem::u8path(File::getAssetsName(ControllerHelpLayout::File)),pack/ControllerHelpLayout::File,error)&&!error,
                "runtime reads exact physical editor-saved file "+kind);
        }
        std::vector<Point> sizes=textSuite?std::vector<Point>{{639,600},{640,600},{1099,720},{1100,720},{1280,720},{960,300}}:std::vector<Point>{{640,600},{1280,720}};
        if(kind=="qingyu"||kind=="default-image"||kind=="single-field"||kind=="old-invalid")sizes={{1280,720}};
        auto canvas=make_shared_surface(SDL_CreateSurface(1280,720,SDL_PIXELFORMAT_ARGB8888));auto* renderer=canvas?SDL_CreateSoftwareRenderer(canvas.get()):nullptr;
        if(!renderer){verify(false,"software renderer creation");continue;}auto* previous=GamepadEssentialUITestAccess::exchangeRenderer(renderer);
        GamepadEssentialUITestAccess::setLogicalSize(sizes[0].x,sizes[0].y);
        {
            ControllerHelpOverlay help;help.setRunning(true);GamepadEssentialUITestAccess::helpTheme(help,themes[0]);
            const bool noGameManager=GameManager::getInstance()==nullptr;
            if(kind=="original")verify(noGameManager,"Title-compatible construction requires no GameManager");
            for(std::size_t index=0;index<sizes.size();++index)
            {
                const auto size=sizes[index];GamepadEssentialUITestAccess::setLogicalSize(size.x,size.y);GamepadEssentialUITestAccess::resizeElementTree(help,size.x,size.y);
                SDL_Rect viewport{0,0,size.x,size.y};SDL_SetRenderViewport(renderer,&viewport);
                engine->renderClear(31,39,47,255);GamepadEssentialUITestAccess::helpDraw(help);
                auto pixels=make_shared_surface(SDL_RenderReadPixels(renderer,&viewport));
                const auto& g=GamepadEssentialUITestAccess::helpGeometry(help);const bool image=GamepadEssentialUITestAccess::helpImage(help)!=nullptr&&size.x>=1100;
                verify(help.rect.x==0&&help.rect.y==0&&help.rect.w==size.x&&help.rect.h==size.y,"same instance stays fullviewport after resize");
                if(textSuite)
                {
                    verify(pixel(pixels,0,0,g.background)&&pixel(pixels,g.outer+2,g.outer+5,g.panelColor)&&pixel(pixels,g.outer+2,g.outer,g.accent),"actual fullscreen/panel/accent colors drawn");
                    if(kind=="original"||kind=="qingyu")
                    {
                        verify(g.outer==33&&g.padding==19&&g.titleFont==27&&g.textFont==15&&g.lineHeight==21&&g.columnGap==43,"six editor numerical inputs reach actual runtime instance");
                        verify(g.background==0xff0b1621&&g.panelColor==0xff1f2a35&&g.accent==0xffcd7a21&&g.title==0xfff0d598
                            &&g.section==0xffdeab74&&g.text==0xffc0dde7&&g.muted==0xff87a4b7,"all seven authored colors read without alpha changes");
                        if(!image&&size.y>=600)
                        {
                            const auto count=[&](unsigned int color,int top,int bottom)
                            {int n=0;for(int y=top;y<std::min(bottom,size.y);++y)for(int x=52;x<size.x-33;++x)if(pixel(pixels,x,y,color))++n;return n;};
                            verify(count(0xfff0d598,43,74)>0&&count(0xff87a4b7,74,99)>0&&count(0xffdeab74,102,123)>0&&count(0xffc0dde7,123,145)>0,
                                "title/subtitle/section/first fixed line visibly use saved colors at actual font/spacing positions");
                            if(size.x==640)verify(count(0xffdeab74,102,123)>5,"two-column section titles rendered");
                            const auto counts=GamepadEssentialUITestAccess::helpTextCounts(help);verify(counts.first==19&&counts.second==13,"both complete fixed sections rendered, no rows removed in short viewports");
                        }
                        if(size.x==1280)
                        {
                            const auto rect=g.imageRectangle(160,80);verify(image&&rect.x==90&&rect.y==102&&rect.w==1100&&rect.h==550,"custom 2:1 transparent diagram uses independent expected aspect rectangle");
                            Uint8 r,b,gr,a;verify(pixels&&SDL_ReadSurfacePixel(pixels.get(),640,350,&r,&gr,&b,&a)&&r>31&&gr>42&&b>53&&r<73&&gr<145&&b<211,"transparent custom image is visibly alpha-composited over panel");
                        }
                    }
                    else if(kind=="default"||kind=="empty")
                    {
                        const char* baseline=std::getenv("JXQY_TEST_CONTROLLER_HELP_BASELINE");
                        if(baseline)
                        {
                            auto old=make_shared_surface(IMG_Load((std::filesystem::u8path(baseline)/("0-"+std::to_string(index)+".png")).u8string().c_str()));
                            verify(equal(pixels,old),"actual new default/empty frame exactly matches retained old production image "+std::to_string(index));
                        }
                    }
                    if(kind=="missing-image")verify(!image,"nonempty invalid image uses real text fallback rather than retry default image");
                    if(kind=="default-image"&&size.x==1280)verify(image,"unspecified image still loads old common diagram");
                    if(kind=="single-field")verify(g.outer==33&&g.padding==16&&g.titleFont==30&&g.textFont==18&&g.lineHeight==24&&g.columnGap==45,"one field overrides only its dynamic inputs");
                    if(kind=="old-invalid")verify(g.outer==25&&g.padding==14&&g.textFont==18&&g.panelColor==0xff191f2b&&g.columnGap==43,"invalid existing values safely default while a valid saved field still applies");
                    if(output)verify(pixels&&SDL_SavePNG(pixels.get(),(artifacts/(kind+"-"+std::to_string(size.x)+".png")).u8string().c_str()),"save representative software output");
                }
                else if(!lifecycle)
                {
                    for(const auto type:{ET_KEYUP,ET_FINGERUP})
                    {help.setRunning(true);verify(GamepadEssentialUITestAccess::dispatchControllerHelpEvent(help,AEvent(type,7,320,240,false))&&GamepadEssentialUITestAccess::controllerHelpIsRunning(help),"release consumed without premature dismissal");}
                    for(const auto type:{ET_KEYDOWN,ET_FINGERDOWN})
                    {help.setRunning(true);verify(GamepadEssentialUITestAccess::dispatchControllerHelpEvent(help,AEvent(type,7,320,240,false))&&!GamepadEssentialUITestAccess::controllerHelpIsRunning(help),"press consumed and modal closes");}
                    help.setRunning(true);verify(help.handleUIAction(UIAction::Details)&&!GamepadEssentialUITestAccess::controllerHelpIsRunning(help),"arbitrary semantic gamepad action dismisses actual authored overlay");
                    verify(help.eventOccupied&&help.coverMouse,"actual authored overlay preserves full modal blocking");
                }
                if(metrics)metrics<<kind<<'\t'<<size.x<<','<<size.y<<'\t'<<g.outer<<','<<g.padding<<','<<g.titleFont<<','<<g.textFont<<','<<g.lineHeight<<','<<g.columnGap<<'\t'<<image<<'\t'<<g.menuTop+g.lineHeight*12-size.y<<'\t'<<noGameManager<<'\n';
                ++frames;
            }
            if(lifecycle)
            {
                const auto scratch=state/"read-once"/ControllerHelpLayout::File;std::filesystem::create_directories(scratch.parent_path());
                std::filesystem::copy_file(pack/ControllerHelpLayout::File,scratch,std::filesystem::copy_options::overwrite_existing);
                File::setUiResourceFallbackRoots({(state/"read-once").u8string(),pack.u8string()},true,selection.commonResourceRoot.u8string());
                ControllerHelpOverlay loaded;verify(GamepadEssentialUITestAccess::helpGeometry(loaded).outer==33,"separate controlled lifecycle copy initially reads authored values");
                {std::ofstream changed(scratch);changed<<"[Init]\nOuterMargin=79\n";}
                GamepadEssentialUITestAccess::resizeElementTree(loaded,1099,720);GamepadEssentialUITestAccess::helpDraw(loaded);
                verify(GamepadEssentialUITestAccess::helpGeometry(loaded).outer==33,"same instance resize/draw does not reread modified disk");
                ControllerHelpOverlay rebuilt;verify(GamepadEssentialUITestAccess::helpGeometry(rebuilt).outer==79,"destroy/rebuild observes new optional input");
                std::weak_ptr<Image_t> released;
                {ControllerHelpOverlay imageOwner;GamepadEssentialUITestAccess::resizeElementTree(imageOwner,1280,720);GamepadEssentialUITestAccess::helpDraw(imageOwner);released=GamepadEssentialUITestAccess::helpImage(imageOwner);
                    verify(!released.expired()&&GamepadEssentialUITestAccess::helpAttempted(imageOwner),"actual diagram loads once during lifetime");}
                verify(released.expired(),"overlay destruction releases its diagram texture");
            }
            if(!textSuite&&!lifecycle)
            {
                GameManager normalGame;configureGameManager(normalGame,selection.activeManifest);
                const bool paused=normalGame.isGameplayPaused();ControllerHelpOverlay inGame;
                verify(GamepadEssentialUITestAccess::helpGeometry(inGame).outer==33,"normal GameManager context reads same saved layout");
                inGame.setRunning(true);verify(inGame.handleUIAction(UIAction::Cancel)&&!GamepadEssentialUITestAccess::controllerHelpIsRunning(inGame),"normal game context preserves semantic close");
                verify(normalGame.isGameplayPaused()==paused,"constructing/dismissing display never changes Game.cpp-owned pause state");
            }
        }
        engine->setFontName(font);GamepadEssentialUITestAccess::exchangeRenderer(previous);SDL_DestroyRenderer(renderer);++groups;
    }
    verify(groups==(textSuite?8:1),"all expected physical products were actually consumed");
    std::cout<<"CONTROLLER_HELP_AUTHORED suite="<<suite<<" groups="<<groups<<" frames="<<frames<<" result="<<ok<<std::endl;
    GamepadEssentialUITestAccess::setLogicalSize(oldWidth,oldHeight);engine->setFontName(font);File::setActiveResourceRoot(oldRoot);File::setAssetsCollectionRoot(oldCollection);
    File::setSharedApplicationRootForTests("");File::setResourceFallbackRoots({});File::setUiResourceFallbackRoots({});Config::useQingyuUi=oldTheme;
    std::filesystem::remove_all(state);if(initializeTtf)TTF_Quit();return ok;
}

bool runTitleResourceReturnTests(int scenario)
{
	const auto repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	const auto root = makeUniqueTestDirectory("jxqy-title-resource-return");
	const auto write = [](const std::filesystem::path& path, const std::string& text)
	{
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	};
	const auto copy = [](const std::filesystem::path& from, const std::filesystem::path& to)
	{
		std::filesystem::create_directories(to.parent_path());
		std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing);
	};
	const auto bytes = [](const std::filesystem::path& path)
	{
		std::ifstream stream(path, std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(stream), {});
	};
	write(root / "resources.ini", "[Collection]\nCommonPath=common\n");
	std::filesystem::create_directories(root / "common");
	copy(repository / "assets/engine/font/font.ttf", root / "engine/font/font.ttf");
	const auto bundledFont = bytes(root / "engine/font/font.ttf");
	const auto ownedFont = bytes(repository / "assets/engine/font/founder-libian.ttf");
	for (const auto* id : {"RETURN_A", "RETURN_B"})
	{
		if (scenario == 1 && std::string(id) == "RETURN_B") continue;
		const auto pack = root / id;
		write(pack / "game_profile.ini", std::string("[Game]\nId=") + id + "\nName=" + id +
			"\nVersion=1.0.0\nType=0\n[Resource]\nTextEncodingConverted=1\n[UI]\nPreferLocal=1\n"
			"[Save]\nNamespace=" + id + "\n[Title]\nMenu=ini/ui/title/title.menu.ini\n");
		const auto directory = pack / "ini/ui/title";
		std::string menu = "[menu]\nwindow=ini/ui/title/window.ini\n";
		int index = 0;
		for (const auto* name : {"initBtn", "loadBtn", "teamBtn", "exitBtn"})
		{
			menu += "[component" + std::to_string(++index) + "]\ntype=FlatTextButton\nname=" + name +
				"\nfile=ini/ui/title/" + name + ".ini\n";
			write(directory / (std::string(name) + ".ini"), "[Init]\nLeft=200\nTop=" +
				std::to_string(100 + index * 60) + "\nWidth=240\nHeight=44\nFont=18\nText=" + name + "\n");
		}
		write(directory / "title.menu.ini", menu);
		write(directory / "window.ini", "[Init]\nWidth=640\nHeight=480\nAlign=alClient\n");
		if (std::string(id) == "RETURN_A")
		{
			copy(repository / "assets/engine/font/founder-libian.ttf", pack / "font/font.ttf");
			copy(repository / "assets/jxqy2/mpc/ui/common/mouse.mpc", pack / "mpc/ui/common/mouse.mpc");
			if (scenario == 4)
			{
				for (const auto* file : {"yesno.menu.ini", "window.ini", "btnyes.ini", "btnno.ini", "label.ini"})
					copy(repository / "assets/jxqy2/ini/ui/yesno" / file, pack / "ini/ui/yesno" / file);
			}
		}
	}
	File::setAssetsCollectionRoot(root.u8string());
	const std::string settings = "[game]\nwindowwidth=640\nwindowheight=480\nfullscreenmode=0\nfont=default\n";
	if (!File::writeSharedApplicationFile(CONFIG_INI, settings.data(), static_cast<int>(settings.size()))) return false;
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
	SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
	struct Script
	{
		std::atomic<bool> alive{true};
		std::atomic<bool> queued{false};
		int scenario = 0, titles = 0, lists = 0;
		bool awaitingTitle = true, initialList = false, finished = false, ok = true;
		bool titleCloseSent = false, titleCloseCancelled = false, listCloseSent = false;
		Uint64 started = 0;
		std::string expected = "RETURN_A";
		const std::vector<char>* bundledFont = nullptr;
		const std::vector<char>* ownedFont = nullptr;
		std::weak_ptr<Element> previousTitle, previousList;
	} script;
	script.scenario = scenario;
	script.bundledFont = &bundledFont;
	script.ownedFont = &ownedFont;
	script.started = SDL_GetTicks();
	const auto step = +[](void* userdata)
	{
		auto& state = *static_cast<Script*>(userdata);
		const auto verify = [&](bool condition, const char* message)
		{
			state.ok = check(condition, message) && state.ok;
		};
		if (state.alive && !state.finished)
		{
			if (SDL_GetTicks() - state.started > 30000)
			{
				verify(false, "actual Game::run title/list cycle completed before timeout");
				Element::requestApplicationQuit();
			}
			Element* owner = GamepadEssentialUITestAccess::currentRunOwner();
			const auto closeWindow = [&]()
			{
				SDL_Event event{};
				event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
				verify(SDL_PushEvent(&event), "submit a native window close request");
			};
			if (state.scenario == 4 && dynamic_cast<Title*>(owner) && !state.titleCloseSent)
			{
				state.titleCloseSent = true;
				closeWindow();
			}
			else if (auto* dialog = dynamic_cast<YesNo*>(owner); dialog && state.scenario == 4)
			{
				verify(!state.listCloseSent && dialog->label && dialog->label->getStr() == u8"是否退出游戏",
					"window close opens the exit confirmation only inside the game");
				if (state.listCloseSent) Element::requestApplicationQuit();
				else state.titleCloseCancelled = dialog->handleUIAction(UIAction::Cancel);
			}
			else if (auto* title = dynamic_cast<Title*>(owner); title && state.awaitingTitle &&
				(state.scenario != 4 || state.titleCloseCancelled))
			{
				++state.titles;
				verify(state.previousList.expired() && GameManager::getInstance() == nullptr,
					"selection scene is released before the next title");
				verify(ResourceManager::instance().getActiveManifest().id == state.expected &&
					File::getActiveSaveNamespace() == state.expected, "new title uses the selected resource and save namespace");
				const bool owned = state.expected == "RETURN_A";
				verify(engineFontMatchesForTests(owned ? *state.ownedFont : *state.bundledFont),
					"title loads its package font or the engine fallback after a game switch");
				verify(engineCursorEmptyForTests() != owned,
					"title reloads the package cursor and does not inherit another game's cursor");
				state.previousTitle = title->shared_from_this();
				const int lastTitle = state.scenario == 1 ? 2 : 3;
				if (state.titles == lastTitle && state.scenario != 2)
				{
					for (int index = 0; index < 3; ++index) title->handleUIAction(UIAction::NavigateDown);
					verify(title->handleUIAction(UIAction::Confirm), "the original title Exit action still ends Game::run");
					state.finished = true;
				}
				else
				{
					verify(title->handleUIAction(UIAction::NavigateUp) && title->handleUIAction(UIAction::Confirm),
						"actual title returns through the universal resource-list action");
					state.awaitingTitle = false;
				}
			}
			else if (auto* selection = dynamic_cast<ResourceSelectScene*>(owner); selection &&
				(!state.awaitingTitle || (state.titles == 0 && !state.initialList)))
			{
				const bool startup = state.titles == 0;
				if (startup)
				{
					verify(state.scenario == 3, "explicit and single-pack starts go directly to the title");
					state.initialList = true;
				}
				else
				{
					++state.lists;
					verify(state.previousTitle.expired() && GameManager::getInstance() == nullptr,
						"old title and gameplay context are released before showing the list");
					verify(GamepadEssentialUITestAccess::selectedResourceGameId(*selection) == state.expected,
						"actual returned list keeps the previous game's selected card");
				}
				verify(engineFontMatchesForTests(*state.bundledFont) &&
					engineCursorEmptyForTests(), "resource list restores its engine font and default cursor");
				if (state.scenario == 4)
				{
					verify(selection->canExitFromMainList(), "returned main list offers direct exit");
					state.awaitingTitle = true;
					state.listCloseSent = true;
					closeWindow();
				}
				else if (state.scenario == 2)
				{
					verify(selection->handleUIAction(UIAction::Cancel), "leaving the returned list exits the application");
					state.finished = true;
				}
				else
				{
					if (!startup) state.expected = state.scenario != 1 && state.titles == 1 ? "RETURN_B" : "RETURN_A";
					state.previousList = selection->shared_from_this();
					verify(GamepadEssentialUITestAccess::selectResourceEntry(*selection,
						GamepadEssentialUITestAccess::resourceEntryIndexByGameId(*selection, state.expected)),
						"choose the next installed resource in the actual list");
					GamepadEssentialUITestAccess::confirmSelectedResource(*selection);
					state.awaitingTitle = true;
				}
			}
		}
		state.queued = false;
	};
	struct TimerContext { Script* script; SDL_MainThreadCallback step; } context{&script, step};
	const auto timer = SDL_AddTimer(20, +[](void* userdata, SDL_TimerID, Uint32 interval) -> Uint32
	{
		auto& context = *static_cast<TimerContext*>(userdata);
		if (!context.script->alive) return 0;
		if (!context.script->queued.exchange(true) && !SDL_RunOnMainThread(context.step, context.script, false))
			context.script->queued = false;
		return interval;
	}, &context);
	int result = -1;
	{
		Game game;
		game.setAssetsArg(root.u8string());
		if (scenario != 3) game.setResourcePackIdArg("RETURN_A");
		game.setSkipStartupVideos(true);
		if (timer) result = game.run();
		script.alive = false;
		if (timer) SDL_RemoveTimer(timer);
	}
	const int expectedTitles = (scenario == 2 || scenario == 4) ? 1 : scenario == 1 ? 2 : 3;
	const int expectedLists = (scenario == 1 || scenario == 2 || scenario == 4) ? 1 : 2;
	const bool finished = scenario == 4 ? (script.titleCloseCancelled && script.listCloseSent) : script.finished;
	const bool ok = script.ok && check(finished && result == erExit && script.titles == expectedTitles &&
		script.lists == expectedLists && script.initialList == (scenario == 3), "actual Game::run completes all title/list transitions and exits without reopening a page");
	std::cout << "Title resource return: scenario=" << scenario << " titles=" << script.titles
		<< " lists=" << script.lists << " startup-list=" << script.initialList << " result=" << result << '\n';
	std::filesystem::remove_all(root);
	return ok;
}

bool runGamepadEssentialUITests()
{
	bool ok = true;
    {
        INIReader defaults;
        defaults.SetBoolean("Init", "Flat", true);
        Button button;
        button.initFromIni(defaults);
        ok = check(button.flatBackgroundColor == 0xFF2C5446 && button.flatBorderColor == 0xFFAB925D
            && button.flatHoverBackgroundColor == button.flatBackgroundColor && button.flatPressedBackgroundColor == button.flatBackgroundColor,
            "flat buttons preserve their existing colors without authored overrides") && ok;
        INIReader authored;
        authored.SetBoolean("Init", "Flat", true);
        authored.SetColor("Init", "BackgroundColor", 0xFF112233);
        authored.SetColor("Init", "HoverBackgroundColor", 0xFF445566);
        authored.SetColor("Init", "PressedBackgroundColor", 0xFF778899);
        authored.SetColor("Init", "BorderColor", 0xFFABCDEF);
        button.initFromIni(authored);
        ok = check(button.flatBackgroundColor == 0xFF112233 && button.flatHoverBackgroundColor == 0xFF445566
            && button.flatPressedBackgroundColor == 0xFF778899 && button.flatBorderColor == 0xFFABCDEF,
            "production Button reads the same normal, hover, pressed and border color fields the editor saves") && ok;
        Scrollbar bar;
        bar.initFromIniWithName(defaults, "");
        ok = check(bar.backgroundColor == 0xFFB7B697, "flat scrollbar keeps its original default track color") && ok;
        bar.initFromIniWithName(authored, "");
        ok = check(bar.backgroundColor == 0xFF112233, "production Scrollbar reads the authored track color") && ok;
        if (const char* savedFile = std::getenv("JXQY_TEST_USABILITY_THUMB_FILE"))
        {
#ifdef _WIN32
            const std::filesystem::path savedPath(_wgetenv(L"JXQY_TEST_USABILITY_THUMB_FILE"));
#else
            const auto savedPath = std::filesystem::u8path(savedFile);
#endif
            std::ifstream input(savedPath, std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(input)), {});
            auto buffer = std::make_unique<char[]>(bytes.size() + 1);
            std::memcpy(buffer.get(), bytes.c_str(), bytes.size() + 1);
            INIReader saved(buffer);
            auto thumb = std::make_shared<Button>();
            thumb->initFromIni(saved);
            ok = check(!bytes.empty() && thumb->flat && thumb->flatBackgroundColor == 0xFFAA00FF,
                "production Button reads the exact file saved through the visible color dialog") && ok;
            auto surface = make_shared_surface(SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_ARGB8888));
            auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
            ok = check(renderer != nullptr, "create software renderer for the visible authored color") && ok;
            if (renderer)
            {
                auto previous = GamepadEssentialUITestAccess::exchangeRenderer(renderer);
                GamepadEssentialUITestAccess::setLogicalSize(32, 32);
                Engine::getInstance()->renderClear(0, 0, 0, 255);
                thumb->rect = {4, 4, 24, 20};
                thumb->onDraw();
                auto pixels = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
                Uint8 red=0, green=0, blue=0, alpha=0;
                ok = check(pixels && SDL_ReadSurfacePixel(pixels.get(), 10, 10, &red, &green, &blue, &alpha)
                    && red == 170 && green == 0 && blue == 255 && alpha == 255,
                    "SDL renders the same purple selected in the actual editor color dialog") && ok;
                if (pixels) if (const char* output = std::getenv("JXQY_TEST_USABILITY_COLOR_IMAGE"))
                    ok = check(IMG_SavePNG(pixels.get(), output), "save authored runtime color pixels") && ok;
                GamepadEssentialUITestAccess::exchangeRenderer(previous);
                SDL_DestroyRenderer(renderer);
            }
        }
    }
	ok = check(
		std::string(JxqyBuildVersion::ReleaseStage) == "Preview",
		"the current program exposes Preview as a display-only release"
		" stage") && ok;
	ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"gamepad essential UI tests start without the SDL video subsystem") && ok;
	Engine::getInstance()->setWindowSize(800, 600);
	ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"setting a headless logical viewport does not initialize SDL video") && ok;
	ok = testControllerPromptContracts() && ok;
	ok = testControllerHelpDismissalContract() && ok;

	const std::filesystem::path repositoryRoot =
		std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
	const std::filesystem::path assetsRoot = repositoryRoot / "assets";
	const char* controllerHelpImageName = "controller-help.png";
	ok = check(std::filesystem::is_regular_file(
		assetsRoot / "common/image/ui/controller_help"
			/ controllerHelpImageName),
		"controller help diagram image exists in common resources") && ok;
	File::setAssetsCollectionRoot(assetsRoot.generic_string());
	File::setActiveResourceRoot("");
	File::setCommonResourceRoot("");
	File::setResourceFallbackRoots({});
	File::setUiResourceFallbackRoots({});
	ResourceManager& resourceManager = ResourceManager::instance();
	ok = testTargetLifeBarLayout() && ok;
	ok = testTitleAspectFitLayout() && ok;
	if (!check(resourceManager.initialize(assetsRoot.generic_string()),
		"gamepad essential UI tests initialize the production resource collection"))
	{
		return false;
	}
	ok = testResourceSelectionController(resourceManager) && ok;
	ok = testPublishedModTitleResources(resourceManager) && ok;
	ok = testResourceSelectionPhysicalFirstAction() && ok;
	ok = testResourceSelectionFooterRendering(assetsRoot) && ok;
	ok = testTitlePhysicalExitLink() && ok;
	ok = testActionOnlyModalSurfaces() && ok;

	std::size_t titleResourceVariants = 0;
	const bool previousTheme = Config::useQingyuUi;
	for (bool qingyu : { false, true })
	{
	Config::useQingyuUi = qingyu;
	for (const auto& discoveredPack : resourceManager.getDiscoveredPacks())
	{
		if (!discoveredPack.isLaunchable()) continue;
		const auto& discoveredManifest = discoveredPack.manifest;
		const auto expectedBase = std::find_if(std::begin(ResourcePacks), std::end(ResourcePacks),
			[&](const auto& candidate)
			{
				return discoveredManifest.uiProfile.empty() ? candidate.gameType == discoveredManifest.type
					: discoveredManifest.uiProfile == candidate.id;
			});
		if (!check(expectedBase != std::end(ResourcePacks), "essential UI profile has a known layout family"))
		{
			ok = false;
			continue;
		}
		ResourcePackExpectation resourcePack = *expectedBase;
		resourcePack.id = discoveredManifest.id.c_str();
		resourcePack.gameType = discoveredManifest.type;
		if (qingyu)
		{
			resourcePack.optionMusicWidth = 236;
			resourcePack.optionSpeedMaximum = 100;
			resourcePack.saveSlotCount = 10;
		}
		if (!checkPack(resourceManager.setActiveResourcePackById(resourcePack.id),
			resourcePack,
			"resource pack can be selected for essential UI tests"))
		{
			ok = false;
			continue;
		}
		const ResourceManifest& manifest = resourceManager.getActiveManifest();
		if (!qingyu && discoveredManifest.id != expectedBase->id)
		{
			// MODs may override individual components within their UI family.
			// Keep the three base-game geometry expectations above fixed.
			INIReader optionDefinition("ini\\ui\\option\\option.menu.ini");
			for (const auto& section : optionDefinition.GetSectionNames())
			{
				const auto componentName = optionDefinition.Get(section, "Name", "");
				if (componentName != "music" && componentName != "speed") continue;
				INIReader source(optionDefinition.Get(section, "File", ""));
				if (componentName == "music") resourcePack.optionMusicWidth = source.GetInteger("Init", "Width", resourcePack.optionMusicWidth);
				else resourcePack.optionSpeedMaximum = source.GetInteger("Init", "Max", resourcePack.optionSpeedMaximum);
			}
			INIReader saveDefinition("ini\\ui\\saveload\\saveload.menu.ini");
			for (const auto& section : saveDefinition.GetSectionNames())
			{
				if (saveDefinition.Get(section, "Name", "") != "listBox") continue;
				INIReader source(saveDefinition.Get(section, "File", ""));
				resourcePack.saveSlotCount = source.GetInteger("Init", "ItemCount", resourcePack.saveSlotCount);
			}
		}
		INIReader titleMenu(manifest.titleMenu.empty() ? "ini\\ui\\title\\title.menu.ini" : manifest.titleMenu);
		for (const auto& section : titleMenu.GetSectionNames())
		{
			if (titleMenu.Get(section, "Name", "") != "initBtn") continue;
			INIReader source(titleMenu.Get(section, "File", ""));
			resourcePack.titleNewGameRect = { static_cast<int>(source.GetInteger("Init", "Left", 0)),
				static_cast<int>(source.GetInteger("Init", "Top", 0)),
				static_cast<int>(source.GetInteger("Init", "Width", 0)),
				static_cast<int>(source.GetInteger("Init", "Height", 0)) };
		}
		ok = checkPack(manifest.type == resourcePack.gameType,
			resourcePack,
			"resource pack exposes the expected game type") && ok;
		std::unique_ptr<char[]> controllerImageData;
		int controllerImageSize = 0;
		const std::string controllerHelpImagePath =
			"image/ui/controller_help/" + std::string(controllerHelpImageName);
		ok = checkPack(File::readFile(
			controllerHelpImagePath,
			controllerImageData,
			controllerImageSize)
			&& controllerImageData != nullptr && controllerImageSize > 0,
			resourcePack,
			"controller help diagram resolves through common resources") && ok;

		GameManager gameManager;
		configureGameManager(gameManager, manifest);
		ok = checkPack(gameManager.global.feature.automaticSave == qingyu,
			resourcePack, "only Qingyu resources declare automatic-save support") && ok;
		ok = testTitleController(resourcePack) && ok;
		ok = testTitleResourceListEntry(resourcePack) && ok;
		++titleResourceVariants;
		ok = testRunningModalSubtreeSurvivesConfigDrivenResize(resourcePack)
			&& ok;
		ok = testSystemController(resourcePack) && ok;
		ok = testOptionController(
			resourcePack, gameManager) && ok;
		ok = testSaveLoadController(
			resourcePack, resourceManager, gameManager) && ok;
        if (std::string(resourcePack.id) == "JXQY2" || std::string(resourcePack.id) == "XJXQY" || std::string(resourcePack.id) == "YYCS")
		{
			ok = testSaveOptionsRendering(resourcePack, assetsRoot) && ok;
		}
		ok = testYesNoAndDialogController(resourcePack) && ok;
		ok = testChooseController(resourcePack) && ok;
		ok = testDisplayOnlyAndPassiveSurfaceContracts(
			resourcePack, gameManager) && ok;
		ok = testTimerRendering(resourcePack, gameManager, assetsRoot) && ok;
	}
	}
	Config::useQingyuUi = previousTheme;

	std::cout << "Title resource coverage: variants=" << titleResourceVariants
		<< " viewport-cases=" << titleResourceVariants * 5 << '\n';
	ok = runAuthoredSystemNoticeTests("essential") && ok;
	ok = runAuthoredHudTests("essential") && ok;
	ok = runAuthoredNpcInfoTests("essential") && ok;
	ok = runAuthoredControllerHelpTests("essential") && ok;
	ok = runAuthoredSystemPageTests() && ok;
	ok = check(resourceManager.setActiveResourcePackById("JXQY2"),
		"gamepad essential UI tests restore the default resource pack") && ok;
	File::setAssetsCollectionRoot(assetsRoot.generic_string());
	ok = check((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0,
		"gamepad essential UI tests finish without SDL video or a window") && ok;
	return ok;
}

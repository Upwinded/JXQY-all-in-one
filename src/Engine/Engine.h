/*
	Engine是供游戏代码调用的公开引擎外观。
	EngineBase封装SDL、FFmpeg等底层实现，不是Engine的公开基类。
	当前保留私有继承以复用历史实现，对外只显式暴露游戏需要的接口。
*/

#pragma once

#include "EngineBase.h"

#include <array>
#include <thread>

enum MusicType
{
	mtNONE = 0,
	mtMUSIC = 1,
	mtSOUND = 2,
	mtTALK = 4
};

class Engine final : private EngineBase
{
#if defined(JXQY_ENABLE_TEST_HOOKS)
	friend class GameplayAutomationTestAccess;
	friend class OriginalMovementRuntimeTestAccess;
	inline static thread_local std::array<int, 3> lastRandomDrawForTests{};
#endif
	friend class CoreLifecycleTestAccess;
	friend class SpatialCoverageTestAccess;
	friend class GamepadEssentialUITestAccess;
	friend class GambleMenuTestAccess;
	friend class FontSelectionTestAccess;
	friend class GamepadWorldRuntimeTestAccess;
	friend class MobileExternalInputRuntimeTestAccess;
	friend bool runMediaRuntimeTests();
private:
	int width = 800;
	int height = 600;
	bool fullScreen = false;

public:
	static Engine* getInstance();
private:
	Engine();
public:
	virtual ~Engine();
private:
	static int engineAppEventHandler(SDL_Event* event);
	void updateApplicationMediaState();
	bool canPrepareRenderFrame() const override;
	std::atomic<bool> applicationQuitRequested = false;
	std::atomic<bool> applicationBackgrounded = false;
	std::atomic<bool> applicationMediaPaused = false;
	bool engineBaseActive = false;
	_channel applicationPausedBGMChannel = nullptr;
	_channel applicationPausedTalkChannel = nullptr;
public:
	void requestApplicationQuit();
	void resetApplicationQuitRequest();
	bool isApplicationQuitRequested() const;
	bool isApplicationActive() const;
	bool isMainThread() const;
	const GameInput::PhysicalInputManager& inputActions() const;
	using EngineBase::setControllerBindings;
	using EngineBase::setBindingCapture;
	bool consumeInputAction(GameInput::InputAction inputAction);
	void releasePhysicalInputsForContextTransition();
	bool isFrameReady() const
	{
		return EngineBase::isFrameReady() &&
			isApplicationActive();
	}

	//初始化引擎
	int init(std::string & windowCaption, int windowWidth, int windowHeight, FullScreenMode fullScreenMode, FullScreenSolutionMode fullScreenSolutionMode, int display);
	//释放引擎
	void destroyEngine();
	//获取窗口尺寸
	void getWindowSize(int& w, int& h);
	Rect getLogicalSafeArea();
	//设置窗口尺寸
	void setWindowSize(int w, int h);
	//获取是否全屏
	FullScreenMode getWindowFullScreen();
	//设置是否全屏
	void setWindowFullScreen(FullScreenMode mode);
	// 桌面端显示器、窗口模式和分辨率设置。
	std::vector<DesktopDisplayInfo> getDesktopDisplays();
	DesktopDisplaySettings getDesktopDisplaySettings();
	bool applyDesktopDisplaySettings(
		const DesktopDisplaySettings& settings);
	//获取当前分辨率
	void getScreenInfo(int& w, int& h);

	//设置鼠标样式
	void setMouseFromImpImage(_shared_imp impImage);

	void setMouseHardware(bool hdCursor);
	bool getMouseHardware();
	void showCursor();
	void hideCursor();
	bool getCursorVisible();
	
	//时间与定时器子程序
	//底层引擎会在处理事件时暂停计时器，此时移动窗体，改变窗体大小等事件会使主进程阻塞，
	//getTimeReferToParentTime()子程序会减掉事件处理的时间。
	//getTime()则会另外再令计算此引擎模块的暂停时间

	// 随机数
	int getRand(int max, int min = 0);

	//得到engine内置定时器的时间
	UTime getTime();

	//系统延时（毫秒）
	void delay(unsigned int t);

	//得到帧率
	int getFPS();
	void drawFPS();

private:
	void drawFPSWithoutLock();

public:

	//绘图子程序
	_shared_image loadImageFromFile(const std::string & fileName);
	_shared_image loadImageFromMem(std::unique_ptr<char[]>& data, int size);
	int saveImageToFile(_shared_image image, int w, int h, const std::string & fileName);
	int saveImageToFile(_shared_image image, const std::string & fileName);
	int saveImageToMem(_shared_image image, int w, int h, std::unique_ptr<char[]>& data);
	int saveImageToMem(_shared_image image, std::unique_ptr<char[]>& data);
	int saveImageToPngMemory(_shared_image image, int width, int height,
		std::unique_ptr<char[]>& data);
	bool pointInImage(_shared_image image, int x, int y);
	_shared_image createNewImageFromImage(_shared_image image);
	_shared_image getGrayscaleImage(_shared_image image);
	void drawImage(_shared_image image, int x, int y, float angle = 0.0f, const PointEx* center = nullptr);
	void drawImage(_shared_image image, Rect* src, Rect* dst);
	void drawImageEx(_shared_image image, Rect* src, Rect* dst, float angle, const PointEx* center);
	void drawAspectFitImage(
		_shared_image image,
		const Rect& sourceRect,
		const Rect& destinationRect,
		bool fadeMirroredBars,
		std::uint8_t alpha = 255,
		UTime mirroredBarsAnimationTime = 0,
		const std::vector<AspectFitPointerRipple>* pointerRipples = nullptr);
	void drawImageWithAlpha(_shared_image image, int x, int y, unsigned char alpha, float angle = 0.0f, const PointEx* center = nullptr);
	void drawImageWithAlpha(_shared_image image, Rect *src, Rect * dst, unsigned char alpha);
	void drawImageWithColor(_shared_image image, int x, int y, unsigned char r, unsigned char g, unsigned char b, float angle = 0.0f, const PointEx* center = nullptr);
	bool drawImageWithColor(_shared_image image, Rect* src, Rect* dst, unsigned char r, unsigned char g, unsigned char b);
	void setImageColorMode(_shared_image image, unsigned char r, unsigned char g, unsigned char b);
	void setImageAlpha(_shared_image image, unsigned char a);
	void drawImageWithBlendAlpha(_shared_image image, int x, int y, unsigned char alpha, SDL_BlendMode blendMode, float angle = 0.0f, const PointEx* center = nullptr);
	//void freeImage(_image image);
	bool getImageSize(_shared_image image, int &w, int &h);
	bool getImageContentBounds(_shared_image image, Rect& bounds, bool ignoreBlack);

	_shared_image createCanvasImage(int w = -1, int h = -1);
	bool setImageAsRenderTarget(_image image);
	bool setSharedImageAsRenderTarget(_shared_image image);
	bool restoreImageRenderTargetAfterAcceptedOperation(
		_image originalTarget,
		const _shared_image& activeTarget);
	_image getRenderTarget();
	void renderClear(uint8_t r = 0, uint8_t g = 0, uint8_t b = 0, uint8_t a = 0);
	void fillRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
	void drawGeometry(_shared_image image, const std::vector<Vertex>& vertices, const std::vector<int>& indices);

	//绘制缩略图子程序
	_shared_image loadSaveShotFromPixels(int w, int h, const char* data, int size);
	bool beginSaveScreen();
	_shared_image endSaveScreen();
	int saveImageToPixels(_shared_image image, int w, int h, std::unique_ptr<char[]>& s);

	_shared_image createImageFromPixelData(const uint8_t* pixelData, int width, int height);

	//天气类图像
	_shared_image createRaindrop();
	_shared_image createSnowflake();
	
	//绘制文字
	void setFontName(const std::string& fontName);
	void setFontFromMem(std::unique_ptr<char[]>& data, int size,
		std::unique_ptr<char[]> fallback = nullptr, int fallbackSize = 0);
	bool measureText(const std::string& text, int size, int& width, int& height);
	_shared_image createText(const std::string& text, int size, unsigned int color);
	_shared_image createTextWithFontData(
		const void* data,
		std::size_t dataSize,
		const std::string& text,
		int size,
		unsigned int color,
		int wrapWidth,
		const void* fallbackData = nullptr, std::size_t fallbackSize = 0);
	void drawText(const std::string& text, int x, int y, int size, unsigned int color);

	//保存字符串到图片子程序
	bool beginDrawTalk(int w, int h);
	bool beginDrawTalk(const _shared_image& target);
	_shared_image endDrawTalk();
	void drawTalk(const std::string& text, int x, int y, int size, unsigned int color);
private:
	enum class TalkDrawingState
	{
		idle,
		beginning,
		drawing,
		ending
	};
	std::mutex _talk_drawing_state_mutex;
	TalkDrawingState _talk_drawing_state = TalkDrawingState::idle;
	std::thread::id _talk_drawing_thread;
	bool _talk_drawing_lock_held = false;
	bool beginDrawTalkInternal(
		int width,
		int height,
		const _shared_image& target);
	void clearTalkDrawingState();
	void releaseTalkDrawingLock();

public:

	//用于绘制屏幕遮盖，一般可用于夜晚、黄昏以及雷电等特殊情景的天色绘制
	void setScreenMask(unsigned char r, unsigned char g, unsigned char b, unsigned char a);
	void drawScreenMask();
	void drawScreenMask(unsigned char r, unsigned char g, unsigned char b, unsigned char a);

	//用于创建普通遮罩
	_shared_image createMask(unsigned char r, unsigned char g, unsigned char b, unsigned char a);
	_shared_image createLumMask();
	//绘制普通遮罩
	void drawMask(_shared_image mask);
	void drawMask(_shared_image mask, Rect * dst);
	//绘制带遮罩的图片
	void drawImageWithMask(_shared_image image, int x, int y, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
	void drawImageWithMask(_shared_image image, int x, int y, _shared_image mask);
	void drawImageWithMask(_shared_image image, Rect *src, Rect * dst, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
	void drawImageWithMask(_shared_image image, Rect *src, Rect * dst, _shared_image mask);
	
	void drawImageWithMaskEx(_shared_image image, int x, int y, unsigned char r, unsigned char g, unsigned char b,
		unsigned char a, unsigned char opacity = 255);
	void drawImageWithMaskEx(_shared_image image, int x, int y, _shared_image mask);
	void drawImageWithMaskEx(_shared_image image, Rect *src, Rect * dst, unsigned char r, unsigned char g, unsigned char b, unsigned char a);
	void drawImageWithMaskEx(_shared_image image, Rect *src, Rect * dst, _shared_image mask);

	//压缩解压等子程序
	void * getMem(int size);
	void freeMem(void * mem);
	int getLZOOutLen(int inLen);
	int lzoCompress(const void * src, unsigned int srcLen, void * dst, lzo_uint * dstLen);
	int lzoDecompress(const void * src, unsigned int srcLen, void * dst, lzo_uint * dstLen);

	//事件子程序
	int getEventCount();
	int getEvent(AEvent& event);
	void pushEvent(AEvent& event);
#if defined(JXQY_ENABLE_AUTOMATION_HOOKS)
	void pushEvent(AEvent&& event)
	{
		pushEvent(event);
	}
#endif
	void acknowledgeLogicalResizeEvent(
		std::uint32_t generation,
		int logicalWidth,
		int logicalHeight);
	bool getKeyPress(KeyCode key);

	bool getMousePressed(MouseButtonCode button);
	void getMousePosition(int& x, int& y);
	std::vector<AEvent> getAllFingersPosition();
	//音频子程序
private:
	float bgmVolume = 1;
	float soundVolume = 1;
	float talkVolume = 1;

	_music bgm = nullptr;
	_channel channelBGM = nullptr;
	_music talk = nullptr;
	_channel channelTalk = nullptr;
	_music getOrLoadCachedSoundFile(const std::string& fileName, bool& cached);
	_channel playCachedSoundFile(const std::string& fileName,
		float x, float y, float volume, const std::string& magicSoundKey);
#if defined(JXQY_ENABLE_TEST_HOOKS)
	std::size_t cachedSoundDecodeCountForTests = 0;
#endif
public:

	//声音通用接口
	_music createMusic(const std::unique_ptr<char[]>& data, int size, bool loop, bool music3d, unsigned char priority = 128);
	_music createMusic(const std::string & fileName, bool loop, bool music3d, unsigned char priority = 128);
	void freeMusic(_music music);
	void setMusicPosition(_channel channel, float x, float y);
	void setMusicVolume(_channel channel, float volume);
	_channel playMusic(_music music, float volume);
	_channel playMusic(_music music, float x, float y, float volume);
	void stopMusic(_channel channel);
	void pauseMusic(_channel channel);
	void resumeMusic(_channel channel);
	bool getMusicPlaying(_channel channel);
	bool soundAutoRelease(_music music, _channel channel);

	//声音专用接口

	//按照音效的默认设置来读取和播放声音
	_music loadSound(const std::unique_ptr<char[]>& data, int size);
	_music loadSound(const std::string & fileName);
	//读取循环播放的音效
	_music loadCircleSound(const std::unique_ptr<char[]>& data, int size);
	_music loadCircleSound(const std::string & fileName);
	void setSoundVolume(float volume);
	float getSoundVolume();
	_channel playSound(_music music, float x, float y, float volume);
	_channel playSound(_music music, float x, float y);
	_channel playSound(_music music);
	bool preloadCachedSoundFile(const std::string& fileName);
	_channel playCachedSoundFile(const std::string& fileName,
		float x = 0.0f, float y = 0.0f, float volume = -1.0f);
	_channel playMagicSoundFile(const std::string& fileName, float x, float y);
	void stopAllSounds();

	//播放结束自动释放
	_channel playSound(const std::unique_ptr<char[]>& data, int size, float x = 0.0f, float y = 0.0f,
		float volume = -1.0f, bool positional = true);
//	_channel playSound(char * data, int size, float x = 0.0f, float y = 0.0f, float volume = -1.0f);
	//按照背景音乐的默认设置来读取和播放声音
	_music loadBGM(const std::unique_ptr<char[]>& data, int size);
	_music loadBGM(const std::string & fileName);
	void setBGMVolume(float volume);
	float getBGMVolume();
	_channel playBGM();
	void stopBGM();
	void pauseBGM();
	void resumeBGM();

	//按照对话配音的默认设置来读取和播放声音
	_music loadTalk(const std::unique_ptr<char[]>& data, int size);
	_music loadTalk(const std::string & fileName);
	void setTalkVolume(float volume);
	float getTalkVolume();
	_channel playtalk();
	void stopTalk();
	void pauseTalk();
	void resumeTalk();
	
public:
	//根据文件名新建视频数据
	_video loadVideo(const std::string& fileName);
	//设置视频显示区域，rect = nullptr 时为全屏模式
	void setVideoRect(_video v, Rect * rect);
	//释放视频数据
	void freeVideo(_video v);

	//更新视频状态，解码视频音频等，应在每次循环中调用
	bool updateVideo(_video v);
	//绘制视频图像
	void drawVideoFrame(_video v);

	//此函数相当于依次调用：updateVideo(v);和drawVideoFrame(v);
	bool onVideoFrame(_video v); 

	//将视频设置为运行状态
	void runVideo(_video v);
	//暂停视频
	void pauseVideo(_video v);
	//恢复视频
	void resumeVideo(_video v);
	//停止视频
	void stopVideo(_video v);
	//从头播放视频
	void resetVideo(_video v);
	//设置视频循环播放，loop为循环次数，0为不循环，负数表示一直循环
	void setVideoLoop(_video v, int loop);
	//视频是否停止播放
	bool getVideoStopped(_video v);

	float getVideoTime(_video v);
public:
	//引擎每一帧都必须执行的处理函数
	//只轮询平台事件，不开始渲染帧
	void pumpEvents();
	//每帧开始前调用
	void frameBegin();
	//每帧结束后调用
	void frameEnd();

	//多线程模式控制
	//当加载线程与渲染线程并发运行时应设为true，单线程运行时为false
	void setMultiThreadedMode(bool enabled);
	bool isMultiThreadedMode() const;

};

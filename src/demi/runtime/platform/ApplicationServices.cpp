#include "demi/runtime/platform/ApplicationServices.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

#if defined(__ANDROID__)
#include <jni.h>
extern "C" void *SDL_GetAndroidJNIEnv(void);
extern "C" void *SDL_GetAndroidActivity(void);
#endif

namespace demi::runtime::platform {
namespace {

std::string safeName(std::string value) {
  std::ranges::transform(value, value.begin(), [](const unsigned char c) {
    return std::isalnum(c) != 0 ? static_cast<char>(std::tolower(c)) : '_';
  });
  return value.empty() ? "demi_game" : value;
}

#if !defined(__ANDROID__)
std::filesystem::path environmentPath(const char *name) {
  const char *value = std::getenv(name);
  return value == nullptr ? std::filesystem::path{} : value;
}
#endif

#if defined(__ANDROID__)
JNIEnv *androidEnvironment() {
  return static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
}

jobject androidActivity() {
  return static_cast<jobject>(SDL_GetAndroidActivity());
}

std::filesystem::path androidPath(const char *methodName) {
  JNIEnv *environment = androidEnvironment();
  jobject activity = androidActivity();
  if (environment == nullptr || activity == nullptr)
    return {};
  const jclass activityClass = environment->GetObjectClass(activity);
  const jmethodID method = environment->GetMethodID(
      activityClass, methodName, "()Ljava/lang/String;");
  auto value = method == nullptr
                   ? nullptr
                   : static_cast<jstring>(
                         environment->CallObjectMethod(activity, method));
  std::filesystem::path result;
  if (value != nullptr) {
    const char *text = environment->GetStringUTFChars(value, nullptr);
    if (text != nullptr) {
      result = text;
      environment->ReleaseStringUTFChars(value, text);
    }
    environment->DeleteLocalRef(value);
  }
  environment->DeleteLocalRef(activityClass);
  return result;
}

SafeAreaInsets androidSafeArea() {
  JNIEnv *environment = androidEnvironment();
  jobject activity = androidActivity();
  if (environment == nullptr || activity == nullptr)
    return {};
  SafeAreaInsets result;
  const jclass activityClass = environment->GetObjectClass(activity);
  const jmethodID getWindow =
      environment->GetMethodID(activityClass, "getWindow",
                               "()Landroid/view/Window;");
  jobject window =
      getWindow == nullptr
          ? nullptr
          : environment->CallObjectMethod(activity, getWindow);
  if (window != nullptr) {
    const jclass windowClass = environment->GetObjectClass(window);
    const jmethodID getDecorView = environment->GetMethodID(
        windowClass, "getDecorView", "()Landroid/view/View;");
    jobject view = getDecorView == nullptr
                       ? nullptr
                       : environment->CallObjectMethod(window, getDecorView);
    if (view != nullptr) {
      const jclass viewClass = environment->GetObjectClass(view);
      const jmethodID getInsets = environment->GetMethodID(
          viewClass, "getRootWindowInsets", "()Landroid/view/WindowInsets;");
      jobject insets =
          getInsets == nullptr
              ? nullptr
              : environment->CallObjectMethod(view, getInsets);
      if (insets != nullptr) {
        const jclass insetsClass = environment->GetObjectClass(insets);
        const auto inset = [&](const char *method) {
          const jmethodID id =
              environment->GetMethodID(insetsClass, method, "()I");
          return id == nullptr
                     ? 0.0F
                     : static_cast<float>(
                           environment->CallIntMethod(insets, id));
        };
        result = {.left = inset("getSystemWindowInsetLeft"),
                  .top = inset("getSystemWindowInsetTop"),
                  .right = inset("getSystemWindowInsetRight"),
                  .bottom = inset("getSystemWindowInsetBottom")};
        environment->DeleteLocalRef(insetsClass);
        environment->DeleteLocalRef(insets);
      }
      environment->DeleteLocalRef(viewClass);
      environment->DeleteLocalRef(view);
    }
    environment->DeleteLocalRef(windowClass);
    environment->DeleteLocalRef(window);
  }
  environment->DeleteLocalRef(activityClass);
  return result;
}

float androidLogicalDpi() {
  JNIEnv *environment = androidEnvironment();
  jobject activity = androidActivity();
  if (environment == nullptr || activity == nullptr)
    return 0.0F;
  const jclass activityClass = environment->GetObjectClass(activity);
  const jmethodID getResources = environment->GetMethodID(
      activityClass, "getResources", "()Landroid/content/res/Resources;");
  jobject resources = getResources == nullptr
                          ? nullptr
                          : environment->CallObjectMethod(activity, getResources);
  float density = 0.0F;
  if (resources != nullptr) {
    const jclass resourcesClass = environment->GetObjectClass(resources);
    const jmethodID getMetrics = environment->GetMethodID(
        resourcesClass, "getDisplayMetrics",
        "()Landroid/util/DisplayMetrics;");
    jobject metrics = getMetrics == nullptr
                          ? nullptr
                          : environment->CallObjectMethod(resources, getMetrics);
    if (metrics != nullptr) {
      const jclass metricsClass = environment->GetObjectClass(metrics);
      const jfieldID densityField =
          environment->GetFieldID(metricsClass, "densityDpi", "I");
      if (densityField != nullptr)
        density = static_cast<float>(
            environment->GetIntField(metrics, densityField));
      environment->DeleteLocalRef(metricsClass);
      environment->DeleteLocalRef(metrics);
    }
    environment->DeleteLocalRef(resourcesClass);
    environment->DeleteLocalRef(resources);
  }
  environment->DeleteLocalRef(activityClass);
  return density;
}
#endif

} // namespace

void ApplicationServices::setStorageRoot(std::filesystem::path root) {
  storageRoot_ = std::move(root);
}

void ApplicationServices::configureStorage(
    const std::string &applicationName,
    const std::filesystem::path &projectDirectory) {
  if (!storageRoot_.empty()) {
    userDataPath_ = storageRoot_ / "data";
    cachePath_ = storageRoot_ / "cache";
    std::filesystem::create_directories(userDataPath_);
    std::filesystem::create_directories(cachePath_);
    return;
  }
  const std::string folder = safeName(applicationName);
#if defined(__ANDROID__)
  userDataPath_ = androidPath("getDemiDataPath") / folder;
  cachePath_ = androidPath("getDemiCachePath") / folder;
#else
  std::filesystem::path dataRoot = environmentPath("XDG_DATA_HOME");
  std::filesystem::path cacheRoot = environmentPath("XDG_CACHE_HOME");
  if (dataRoot.empty()) {
    const std::filesystem::path home = environmentPath("HOME");
    dataRoot = home.empty() ? projectDirectory / ".data"
                            : home / ".local" / "share";
  }
  if (cacheRoot.empty()) {
    const std::filesystem::path home = environmentPath("HOME");
    cacheRoot =
        home.empty() ? projectDirectory / ".cache" : home / ".cache";
  }
  userDataPath_ = dataRoot / folder;
  cachePath_ = cacheRoot / folder;
#endif
  if (userDataPath_.empty())
    userDataPath_ = projectDirectory / ".data";
  if (cachePath_.empty())
    cachePath_ = projectDirectory / ".cache";
  std::error_code ignored;
  std::filesystem::create_directories(userDataPath_, ignored);
  std::filesystem::create_directories(cachePath_, ignored);
}

void ApplicationServices::updateDisplay(const int width, const int height,
                                        const float logicalDpi,
                                        SafeAreaInsets safeArea) {
#if defined(__ANDROID__)
  if (safeArea.left == 0.0F && safeArea.top == 0.0F &&
      safeArea.right == 0.0F && safeArea.bottom == 0.0F)
    safeArea = androidSafeArea();
  const float platformDpi = androidLogicalDpi();
#else
  const float platformDpi = 0.0F;
#endif
  const int nextWidth = std::max(width, 1);
  const int nextHeight = std::max(height, 1);
  const bool displayChanged = nextWidth != width_ || nextHeight != height_;
  const bool safeAreaChanged = safeArea.left != safeArea_.left ||
                               safeArea.top != safeArea_.top ||
                               safeArea.right != safeArea_.right ||
                               safeArea.bottom != safeArea_.bottom;
  width_ = nextWidth;
  height_ = nextHeight;
  logicalDpi_ =
      std::max(platformDpi > 0.0F ? platformDpi : logicalDpi, 1.0F);
  uiScale_ = std::clamp(logicalDpi_ / 96.0F, 0.5F, 4.0F);
  safeArea_ = safeArea;
  orientation_ = width_ >= height_ ? Orientation::Landscape
                                    : Orientation::Portrait;
  if (displayChanged)
    lifecycleEvents_.push_back(
        {.type = "display_changed", .generation = ++lifecycleGeneration_});
  if (safeAreaChanged)
    lifecycleEvents_.push_back(
        {.type = "safe_area_changed", .generation = ++lifecycleGeneration_});
}

void ApplicationServices::setFocused(const bool focused) {
  if (focused_ == focused)
    return;
  focused_ = focused;
  lifecycleEvents_.push_back(
      {.type = focused ? "focus_gained" : "focus_lost",
       .generation = ++lifecycleGeneration_});
}
void ApplicationServices::setMinimized(const bool minimized) {
  if (minimized_ == minimized)
    return;
  minimized_ = minimized;
  lifecycleEvents_.push_back(
      {.type = minimized ? "minimized" : "restored",
       .generation = ++lifecycleGeneration_});
}
void ApplicationServices::setSuspended(const bool suspended) {
  if (suspended_ == suspended)
    return;
  suspended_ = suspended;
  lifecycleEvents_.push_back(
      {.type = suspended ? "suspended" : "resumed",
       .generation = ++lifecycleGeneration_});
}
void ApplicationServices::notifyLowMemory() {
  ++lowMemoryGeneration_;
  lifecycleEvents_.push_back(
      {.type = "low_memory", .generation = ++lifecycleGeneration_});
}
void ApplicationServices::notifyBackRequested() {
  lifecycleEvents_.push_back(
      {.type = "back_requested", .generation = ++lifecycleGeneration_});
}
void ApplicationServices::setKeyboardVisible(const bool visible) {
  keyboardVisible_ = visible;
#if defined(__ANDROID__)
  JNIEnv *environment = androidEnvironment();
  jobject activity = androidActivity();
  if (environment != nullptr && activity != nullptr) {
    const jclass activityClass = environment->GetObjectClass(activity);
    const jmethodID method = environment->GetMethodID(
        activityClass, "setDemiKeyboardVisible", "(Z)V");
    if (method != nullptr)
      environment->CallVoidMethod(activity, method,
                                  visible ? JNI_TRUE : JNI_FALSE);
    environment->DeleteLocalRef(activityClass);
  }
#endif
}
void ApplicationServices::requestOrientation(const Orientation orientation) {
  requestedOrientation_ = orientation;
#if defined(__ANDROID__)
  JNIEnv *environment = androidEnvironment();
  jobject activity = androidActivity();
  if (environment == nullptr || activity == nullptr)
    return;
  const jclass activityClass = environment->GetObjectClass(activity);
  const jmethodID method = environment->GetMethodID(
      activityClass, "setRequestedOrientation", "(I)V");
  if (method != nullptr) {
    const jint requested = orientation == Orientation::Portrait
                               ? 1
                               : orientation == Orientation::Landscape ? 0
                                                                       : -1;
    environment->CallVoidMethod(activity, method, requested);
  }
  environment->DeleteLocalRef(activityClass);
#endif
}
void ApplicationServices::setClipboardHandlers(
    std::function<std::string()> reader,
    std::function<void(const std::string &)> writer) {
  clipboardReader_ = std::move(reader);
  clipboardWriter_ = std::move(writer);
}
std::string ApplicationServices::clipboard() const {
  return clipboardReader_ ? clipboardReader_() : clipboardFallback_;
}
void ApplicationServices::setClipboard(const std::string &text) {
  clipboardFallback_ = text;
  if (clipboardWriter_)
    clipboardWriter_(text);
}
void ApplicationServices::configurePermissions(
    std::vector<std::string> declaredPermissions) {
  permissions_.configure(std::move(declaredPermissions));
}
void ApplicationServices::setPermissionRequester(
    PermissionRequester requester) {
  permissions_.setRequester(std::move(requester));
}
PermissionState
ApplicationServices::permissionState(const std::string_view permission) const {
  return permissions_.state(permission);
}
bool ApplicationServices::requestPermission(std::string permission,
                                            std::string &error) {
  return permissions_.request(std::move(permission), error);
}
std::vector<PermissionEvent> ApplicationServices::takePermissionEvents() {
  return permissions_.takeEvents();
}
std::vector<ApplicationLifecycleEvent>
ApplicationServices::takeLifecycleEvents() {
  return std::exchange(lifecycleEvents_, {});
}
int ApplicationServices::width() const { return width_; }
int ApplicationServices::height() const { return height_; }
float ApplicationServices::logicalDpi() const { return logicalDpi_; }
float ApplicationServices::uiScale() const { return uiScale_; }
SafeAreaInsets ApplicationServices::safeArea() const { return safeArea_; }
Orientation ApplicationServices::orientation() const { return orientation_; }
Orientation ApplicationServices::requestedOrientation() const {
  return requestedOrientation_;
}
bool ApplicationServices::focused() const { return focused_; }
bool ApplicationServices::minimized() const { return minimized_; }
bool ApplicationServices::suspended() const { return suspended_; }
bool ApplicationServices::keyboardVisible() const { return keyboardVisible_; }
unsigned ApplicationServices::lowMemoryGeneration() const {
  return lowMemoryGeneration_;
}
const std::filesystem::path &ApplicationServices::userDataPath() const {
  return userDataPath_;
}
const std::filesystem::path &ApplicationServices::cachePath() const {
  return cachePath_;
}

const char *orientationName(const Orientation orientation) {
  if (orientation == Orientation::Portrait)
    return "portrait";
  if (orientation == Orientation::Landscape)
    return "landscape";
  return "unspecified";
}

} // namespace demi::runtime::platform

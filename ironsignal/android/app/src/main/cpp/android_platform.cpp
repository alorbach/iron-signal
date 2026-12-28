// Android glue for the engine: working directory, audio across pause/resume and
// the system back button.
//
// Pause needs no code for the simulation: SDL blocks the game thread inside
// SDL_PollEvent while the activity is in the background, and the engine already
// reacts to the minimise/focus window events. OpenAL however is not managed by
// SDL, so its device has to be stopped here.

#include "paths.h"

#include <SDL.h>
#include <al.h>
#include <alc.h>
#include <alext.h>
#include <jni.h>
#include <unistd.h>

namespace
{
    void Set_Audio_Paused(bool paused)
    {
        ALCcontext* context = alcGetCurrentContext();
        if (context == nullptr) {
            return;
        }
        ALCdevice* device = alcGetContextsDevice(context);
        if (device == nullptr || !alcIsExtensionPresent(device, "ALC_SOFT_pause_device")) {
            return;
        }
        const char* name = paused ? "alcDevicePauseSOFT" : "alcDeviceResumeSOFT";
        auto function = reinterpret_cast<LPALCDEVICEPAUSESOFT>(alcGetProcAddress(device, name));
        if (function != nullptr) {
            function(device);
        }
    }

    int Watch_Events(void*, SDL_Event* event)
    {
        switch (event->type) {
        case SDL_APP_WILLENTERBACKGROUND:
            Set_Audio_Paused(true);
            break;
        case SDL_APP_DIDENTERFOREGROUND:
            Set_Audio_Paused(false);
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            // Back acts as Escape (game menu).
            if (event->key.keysym.scancode == SDL_SCANCODE_AC_BACK) {
                SDL_Event escape = *event;
                escape.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
                escape.key.keysym.sym = SDLK_ESCAPE;
                SDL_PushEvent(&escape);
            }
            break;
        }
        return 1;
    }
} // namespace

void IronSignal_Android_Init()
{
    // The process starts in "/", which is not writable.
    if (chdir(Paths.User_Path()) != 0) {
        SDL_Log("Iron Signal: cannot enter %s", Paths.User_Path());
    }
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_AddEventWatch(Watch_Events, nullptr);
}

// Fetches a file of LATER.TXT, see redalert/later.h for the answers.
int IronSignal_Android_Fetch(char const* path)
{
    const int none = 2;
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (env == nullptr || activity == nullptr) {
        return none;
    }
    int state = none;
    jclass type = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(type, "fetchLater", "(Ljava/lang/String;)I");
    jstring text = env->NewStringUTF(path);
    if (method != nullptr && text != nullptr) {
        state = env->CallIntMethod(activity, method, text);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        state = none;
    }
    // This is asked in every picture while something is on its way.
    env->DeleteLocalRef(text);
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return state;
}

// A match of the lobby is over; GameActivity brings the lobby back to the front.
void IronSignal_Android_Match_Ended(char const* reason)
{
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (env == nullptr || activity == nullptr) {
        return;
    }
    jmethodID method = env->GetMethodID(env->GetObjectClass(activity), "matchEnded", "(Ljava/lang/String;)V");
    if (method != nullptr) {
        env->CallVoidMethod(activity, method, env->NewStringUTF(reason));
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
}

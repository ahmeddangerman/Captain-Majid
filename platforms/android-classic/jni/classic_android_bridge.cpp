#include "classic_android_state.hpp"

#include <jni.h>
#include <SDL.h>

#include <exception>
#include <limits>
#include <mutex>
#include <vector>

namespace {
using captain::android_classic::ClientState;
ClientState client;
std::mutex client_mutex;

void pause_client() {
    std::lock_guard<std::mutex> lock(client_mutex);
    client.set_active(false);
}

void draw_frame(SDL_Renderer* renderer, const captain::android_classic::FrameState& frame) {
    SDL_RenderSetLogicalSize(renderer, frame.width, frame.height);
    SDL_SetRenderDrawColor(renderer, 10, 17, 28, 255);
    SDL_RenderClear(renderer);
    const SDL_Rect pitch{frame.pitch.x, frame.pitch.y, frame.pitch.width, frame.pitch.height};
    SDL_SetRenderDrawColor(renderer, 34, 107, 76, 255);
    SDL_RenderFillRect(renderer, &pitch);
    SDL_SetRenderDrawColor(renderer, 215, 235, 221, 255);
    SDL_RenderDrawRect(renderer, &pitch);
    SDL_RenderDrawLine(renderer, pitch.x + pitch.w / 2, pitch.y,
                      pitch.x + pitch.w / 2, pitch.y + pitch.h - 1);
    // Input diagnostics only: no invented match simulation or original assets.
    const int size = pitch.h / 12 > 2 ? pitch.h / 12 : 2;
    for (int bit = 0; bit != 9; ++bit) {
        const bool pressed = (frame.buttons & (1 << bit)) != 0;
        SDL_SetRenderDrawColor(renderer, pressed ? 245 : 55, pressed ? 193 : 76,
                              pressed ? 80 : 94, 255);
        SDL_Rect indicator{pitch.x + size + bit * (size + 2), pitch.y + size, size, size};
        SDL_RenderFillRect(renderer, &indicator);
    }
    SDL_RenderPresent(renderer);
}
}

extern "C" JNIEXPORT void JNICALL
Java_org_captain_classic_ClassicActivity_nativeSetActive(JNIEnv* env, jobject activity, jboolean active) {
    (void)env;
    (void)activity;
    std::lock_guard<std::mutex> lock(client_mutex);
    client.set_active(active == JNI_TRUE);
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_captain_classic_ClassicActivity_nativeLogicalText(JNIEnv* env, jobject activity, jint language) {
    (void)activity;
    try {
        const auto view = ClientState::demo_dialogue(language);
        const auto& text = view.body_logical_revealed;
        if (text.size() > static_cast<std::size_t>(std::numeric_limits<jsize>::max())) return nullptr;
        auto result = env->NewByteArray(static_cast<jsize>(text.size()));
        if (result) env->SetByteArrayRegion(result, 0, static_cast<jsize>(text.size()),
                                          reinterpret_cast<const jbyte*>(text.data()));
        return result;
    } catch (const std::exception& error) {
        const auto type = env->FindClass("java/lang/IllegalStateException");
        if (type) env->ThrowNew(type, error.what());
        return nullptr;
    }
}

extern "C" JNIEXPORT jintArray JNICALL
Java_org_captain_classic_TouchOverlayView_nativeConfigure(
    JNIEnv* env, jobject overlay, jint width, jint height, jint left, jint top,
    jint right, jint bottom, jint mode, jboolean rtl, jboolean left_handed) {
    (void)overlay;
    std::lock_guard<std::mutex> lock(client_mutex);
    try {
        const auto geometry = client.configure(width, height, left, top, right, bottom,
                                               mode, rtl == JNI_TRUE, left_handed == JNI_TRUE);
        const std::vector<jint> words(geometry.begin(), geometry.end());
        auto result = env->NewIntArray(static_cast<jsize>(words.size()));
        if (result && !words.empty()) env->SetIntArrayRegion(result, 0, static_cast<jsize>(words.size()), words.data());
        if (!result || env->ExceptionCheck()) client.invalidate_layout();
        return result;
    } catch (const std::exception& error) {
        client.invalidate_layout();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Classic touch layout: %s", error.what());
        return env->NewIntArray(0);
    }
}

extern "C" JNIEXPORT jint JNICALL
Java_org_captain_classic_TouchOverlayView_nativePointer(
    JNIEnv* env, jobject overlay, jint action, jint pointer_id, jint x, jint y) {
    (void)env;
    (void)overlay;
    std::lock_guard<std::mutex> lock(client_mutex);
    client.pointer(action, pointer_id, x, y);
    return static_cast<jint>(client.packed_buttons());
}

extern "C" JNIEXPORT void JNICALL
Java_org_captain_classic_TouchOverlayView_nativeReset(JNIEnv* env, jobject overlay) {
    (void)env;
    (void)overlay;
    std::lock_guard<std::mutex> lock(client_mutex);
    client.reset_pointers();
}

extern "C" int SDL_main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_Init: %s", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_Window* window = SDL_CreateWindow("Captain Classic client scaffold",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (window && !renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!window || !renderer) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL window/renderer: %s", SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT || event.type == SDL_APP_TERMINATING ||
                (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) running = false;
            // Android's UI thread alone owns resume/focus and pointer release.
            // A queued SDL loss event may belong to an earlier lifecycle state.
        }
        captain::android_classic::FrameState frame;
        {
            std::lock_guard<std::mutex> lock(client_mutex);
            frame = client.frame();
        }
        if (frame.configured && frame.active) draw_frame(renderer, frame);
        else SDL_Delay(32);
    }
    pause_client();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

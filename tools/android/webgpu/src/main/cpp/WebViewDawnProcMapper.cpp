#include <jni.h>
#include <vector>
#include <dawn/dawn_proc.h>
#include <dawn/dawn_proc_table.h>
#include "webgpu_android.h"

#include <android/log.h>
#define LOG_TAG "WebViewDawnProcMapper"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

extern "C" bool wgpuInitializeBundledDawn(const int* requiredFeatures, size_t requiredFeaturesCount);

extern "C" JNIEXPORT jboolean JNICALL
Java_androidx_webgpu_helper_WebGpuUtils_nativeInitializeBundledDawn(JNIEnv* env, jclass clazz, jintArray requiredFeatures) {
    LOGI("Java_androidx_webgpu_helper_WebGpuUtils_nativeInitializeBundledDawn called");
    std::vector<int> features;
    if (requiredFeatures != nullptr && env != nullptr) {
        jsize len = env->GetArrayLength(requiredFeatures);
        features.resize(len);
        env->GetIntArrayRegion(requiredFeatures, 0, len, features.data());
    }

    bool success = wgpuInitializeBundledDawn(features.data(), features.size());
    if (!success && env != nullptr && !env->ExceptionCheck()) {
        jclass exClass = env->FindClass("androidx/webgpu/WebGpuRuntimeException");
        if (exClass) {
            env->ThrowNew(exClass, "Failed to initialize bundled Dawn: missing core or required conditional WebGPU API.");
        }
        return JNI_FALSE;
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_androidx_webgpu_helper_WebGpuUtils_nativeSetDawnGetProcAddress(JNIEnv* env, jclass clazz, jlong getProcAddressPtr, jintArray requiredFeatures) {
    LOGI("Java_androidx_webgpu_helper_WebGpuUtils_nativeSetDawnGetProcAddress called with address %lld", (long long)getProcAddressPtr);
    if (getProcAddressPtr == 0) {
        LOGE("nativeSetDawnGetProcAddress failed: getProcAddressPtr is 0 (NULL).");
        if (env != nullptr && !env->ExceptionCheck()) {
            jclass exClass = env->FindClass("androidx/webgpu/WebGpuRuntimeException");
            if (exClass) {
                env->ThrowNew(exClass, "Failed to initialize WebGPU: Dawn getProcAddress pointer is NULL (0). Ensure the installed Android System WebView supports WebGPU.");
            }
        }
        return;
    }
    std::vector<int> features;
    if (requiredFeatures != nullptr && env != nullptr) {
        jsize len = env->GetArrayLength(requiredFeatures);
        features.resize(len);
        env->GetIntArrayRegion(requiredFeatures, 0, len, features.data());
    }

    WGPUProcGetProcAddress getProcAddress = reinterpret_cast<WGPUProcGetProcAddress>(getProcAddressPtr);
    bool success = wgpuInitializeDawnProcs(getProcAddress, features.data(), features.size());
    if (!success && env != nullptr && !env->ExceptionCheck()) {
        jclass exClass = env->FindClass("androidx/webgpu/WebGpuRuntimeException");
        if (exClass) {
            env->ThrowNew(exClass, "Failed to initialize WebGPU: missing core or required conditional WebGPU API.");
        }
    }
}


// AUTO-GENERATED FILE. DO NOT EDIT.
#include <dawn/dawn_proc.h>
#include <dawn/dawn_proc_table.h>
#include <string.h>
#include <android/log.h>
#include <mutex>
#include <unordered_set>
#include <vector>
#include <dlfcn.h>
#include <jni.h>
#include "webgpu_android.h"

#define LOG_TAG "WebViewDawnProcInitializer"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

std::unordered_set<int> g_SupportedConditionalFeatures;
std::mutex g_featuresMutex;

bool isConditionalFeatureSupported(int feature_id) {
    std::lock_guard<std::mutex> lock(g_featuresMutex);
    return g_SupportedConditionalFeatures.count(feature_id) > 0;
}

extern "C" __attribute__((visibility("default"))) bool wgpuIsFeatureSupported(int feature_id) {
    return isConditionalFeatureSupported(feature_id);
}

static bool InitializeDawnProcsInternal(
    WGPUProcGetProcAddress getProcAddress,
    const int* requiredFeatures,
    size_t requiredFeaturesCount,
    const DawnProcTable* baseProcs = nullptr
) {
    std::lock_guard<std::mutex> lock(g_featuresMutex);
    g_SupportedConditionalFeatures.clear();

    std::unordered_set<int> requiredFeatureSet;
    if (requiredFeatures != nullptr && requiredFeaturesCount > 0) {
        for (size_t i = 0; i < requiredFeaturesCount; ++i) {
            requiredFeatureSet.insert(requiredFeatures[i]);
        }
    }

#if defined(WEBGPU_C_BUNDLED)
    return true;
#else
    DawnProcTable newProcs = {};
    const uint8_t* libVersion = dawnProcGetVersion();
    memcpy(newProcs.version, libVersion, 20);
    newProcs.getProcAddress = getProcAddress ? getProcAddress : (baseProcs ? baseProcs->getProcAddress : nullptr);

    std::unordered_map<int, bool> featureHasMissingProc;

    {% for function in by_category["function"] %}
        {% if function.name.get() != "get proc address" %}
            {
                WGPUProc procPtr = nullptr;
                if (getProcAddress) {
                    procPtr = reinterpret_cast<WGPUProc>(getProcAddress({"{{as_cMethod(None, function.name)}}", sizeof("{{as_cMethod(None, function.name)}}") - 1}));
                } else if (baseProcs) {
                    procPtr = reinterpret_cast<WGPUProc>(baseProcs->{{as_varName(function.name)}});
                }

                {% if function.is_core and not function.is_experimental %}
                if (!procPtr) {
                    LOGE("Missing core API: {{as_cMethod(None, function.name)}}");
                    return false;
                }
                newProcs.{{as_varName(function.name)}} = reinterpret_cast<{{as_cProc(None, function.name)}}>(procPtr);
                {% elif function.is_experimental %}
                newProcs.{{as_varName(function.name)}} = reinterpret_cast<{{as_cProc(None, function.name)}}>(procPtr);
                {% else %}
                if (procPtr != nullptr) {
                    newProcs.{{as_varName(function.name)}} = reinterpret_cast<{{as_cProc(None, function.name)}}>(procPtr);
                    if (featureHasMissingProc.find({{function.conditional_feature_id}}) == featureHasMissingProc.end()) {
                        featureHasMissingProc[{{function.conditional_feature_id}}] = false;
                    }
                } else {
                    newProcs.{{as_varName(function.name)}} = nullptr;
                    featureHasMissingProc[{{function.conditional_feature_id}}] = true;
                    if (requiredFeatureSet.count({{function.conditional_feature_id}}) > 0) {
                        LOGE("Missing required conditional API: {{as_cMethod(None, function.name)}}");
                        return false;
                    }
                }
                {% endif %}
            }
        {% endif %}
    {% endfor %}

    {% for (type, methods) in c_methods_sorted_by_parent %}
        {% for method in methods %}
            {
                WGPUProc procPtr = nullptr;
                if (getProcAddress) {
                    procPtr = reinterpret_cast<WGPUProc>(getProcAddress({"{{as_cMethod(type.name, method.name)}}", sizeof("{{as_cMethod(type.name, method.name)}}") - 1}));
                } else if (baseProcs) {
                    procPtr = reinterpret_cast<WGPUProc>(baseProcs->{{as_varName(type.name, method.name)}});
                }

                {% if method.is_core and not method.is_experimental %}
                if (!procPtr) {
                    LOGE("Missing core API: {{as_cMethod(type.name, method.name)}}");
                    return false;
                }
                newProcs.{{as_varName(type.name, method.name)}} = reinterpret_cast<{{as_cProc(type.name, method.name)}}>(procPtr);
                {% elif method.is_experimental %}
                newProcs.{{as_varName(type.name, method.name)}} = reinterpret_cast<{{as_cProc(type.name, method.name)}}>(procPtr);
                {% else %}
                if (procPtr != nullptr) {
                    newProcs.{{as_varName(type.name, method.name)}} = reinterpret_cast<{{as_cProc(type.name, method.name)}}>(procPtr);
                    if (featureHasMissingProc.find({{method.conditional_feature_id}}) == featureHasMissingProc.end()) {
                        featureHasMissingProc[{{method.conditional_feature_id}}] = false;
                    }
                } else {
                    newProcs.{{as_varName(type.name, method.name)}} = nullptr;
                    featureHasMissingProc[{{method.conditional_feature_id}}] = true;
                    if (requiredFeatureSet.count({{method.conditional_feature_id}}) > 0) {
                        LOGE("Missing required conditional API: {{as_cMethod(type.name, method.name)}}");
                        return false;
                    }
                }
                {% endif %}
            }
        {% endfor %}
    {% endfor %}

    for (const auto& entry : featureHasMissingProc) {
        if (!entry.second) {
            g_SupportedConditionalFeatures.insert(entry.first);
        }
    }

    dawnProcSetProcs(&newProcs);
    return true;
#endif
}

#if defined(WEBGPU_C_BUNDLED)
#include <dawn/native/DawnNative.h>
#endif

extern "C" __attribute__((visibility("default"))) bool wgpuInitializeBundledDawn(
    const int* requiredFeatures,
    size_t requiredFeaturesCount
) {
#if defined(WEBGPU_C_BUNDLED)
    const DawnProcTable* baseProcs = &dawn::native::GetProcs();
    bool success = InitializeDawnProcsInternal(nullptr, requiredFeatures, requiredFeaturesCount, baseProcs);
    if (success) {
        LOGI("Successfully initialized unified bundled Dawn statically.");
    }
    return success;
#else
    void* handle = dlopen("libwebgpu_c_bundled.so", RTLD_NOW);
    if (!handle) {
        handle = dlopen("libwebgpu_dawn_shared.so", RTLD_NOW);
    }
    if (!handle) {
        LOGE("Failed to load bundled Dawn library: %s", dlerror());
        return false;
    }
    
    typedef const DawnProcTable* (*GetProcsFunc)();
    GetProcsFunc getProcs = (GetProcsFunc)dlsym(handle, "getBundledDawnProcs");
    if (!getProcs) {
        LOGE("Failed to find getBundledDawnProcs: %s", dlerror());
        dlclose(handle);
        return false;
    }

    const DawnProcTable* baseProcs = getProcs();
    if (!baseProcs) {
        LOGE("getBundledDawnProcs returned nullptr");
        dlclose(handle);
        return false;
    }

    bool success = InitializeDawnProcsInternal(nullptr, requiredFeatures, requiredFeaturesCount, baseProcs);
    if (success) {
        LOGI("Successfully initialized bundled Dawn dynamically.");
    }
    return success;
#endif
}

extern "C" __attribute__((visibility("default"))) bool wgpuInitializeDawnProcs(
    WGPUProcGetProcAddress getProcAddress,
    const int* requiredFeatures,
    size_t requiredFeaturesCount
) {
    LOGI("wgpuInitializeDawnProcs called for WebView mode. getProcAddress = %p, features count = %zu", getProcAddress, requiredFeaturesCount);
    if (!getProcAddress) {
        LOGE("wgpuInitializeDawnProcs failed: getProcAddress is NULL. WebView proc address getter must be provided. Use wgpuInitializeBundledDawn for bundled mode.");
        return false;
    }
    return InitializeDawnProcsInternal(getProcAddress, requiredFeatures, requiredFeaturesCount, nullptr);
}

void InitializeDawnProcsFromWebView(WGPUProcGetProcAddress getProcAddress, JNIEnv* env, jintArray requiredFeatures) {
    LOGI("InitializeDawnProcsFromWebView called via JNI");
    if (!getProcAddress) {
        LOGE("InitializeDawnProcsFromWebView failed: getProcAddress is NULL.");
        if (env != nullptr && !env->ExceptionCheck()) {
            jclass exceptionClass = env->FindClass("androidx/webgpu/WebGpuRuntimeException");
            if (exceptionClass) {
                env->ThrowNew(exceptionClass, "Failed to initialize WebGPU: getProcAddress pointer is NULL.");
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

    bool success = wgpuInitializeDawnProcs(getProcAddress, features.data(), features.size());
    if (!success && env != nullptr && !env->ExceptionCheck()) {
        jclass exceptionClass = env->FindClass("androidx/webgpu/WebGpuRuntimeException");
        if (exceptionClass) {
            env->ThrowNew(exceptionClass, "Failed to initialize WebGPU: missing core or required conditional API in driver.");
        }
    }
}


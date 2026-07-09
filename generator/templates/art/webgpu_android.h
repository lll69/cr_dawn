// AUTO-GENERATED FILE. DO NOT EDIT.
#ifndef WEBGPU_ANDROID_H_
#define WEBGPU_ANDROID_H_

#include <stddef.h>
#include <stdbool.h>

// Macro for marking conditional WebGPU APIs in C/C++.
// If WEBGPU_ALLOW_CONDITIONAL_APIS (or WEBGPU_ALLOW_CONDITIONAL_API) is defined, opt-in is enabled and compiler warnings/errors are suppressed.
#if defined(WEBGPU_ALLOW_CONDITIONAL_APIS) || defined(WEBGPU_ALLOW_CONDITIONAL_API)
    #define WGPU_CONDITIONAL_API
#else
    #if defined(__GNUC__) || defined(__clang__)
        #define WGPU_CONDITIONAL_API __attribute__((unavailable("This WebGPU API is conditional and may not be supported on all WebView implementations. Require feature in wgpuInitializeDawnProcs and check wgpuIsFeatureSupported(). Define WEBGPU_ALLOW_CONDITIONAL_APIS to opt-in.")))
    #elif defined(__cplusplus)
        #define WGPU_CONDITIONAL_API [[deprecated("This WebGPU API is conditional and may not be supported on all WebView implementations. Require feature in wgpuInitializeDawnProcs and check wgpuIsFeatureSupported(). Define WEBGPU_ALLOW_CONDITIONAL_APIS to opt-in.")]]
    #else
    #endif
#endif

// Macro for marking experimental WebGPU APIs in C/C++.
// If WEBGPU_ALLOW_EXPERIMENTAL_APIS is defined, opt-in is enabled and compiler warnings/errors are suppressed.
#if defined(WEBGPU_ALLOW_EXPERIMENTAL_APIS) || defined(WEBGPU_ALLOW_EXPERIMENTAL_API)
    #define WGPU_EXPERIMENTAL_API
#else
    #if defined(__GNUC__) || defined(__clang__)
        #define WGPU_EXPERIMENTAL_API __attribute__((unavailable("This WebGPU API is experimental and requires the bundled Dawn native library from Jetpack. Define WEBGPU_ALLOW_EXPERIMENTAL_APIS to opt-in.")))
    #elif defined(__cplusplus)
        #define WGPU_EXPERIMENTAL_API [[deprecated("This WebGPU API is experimental and requires the bundled Dawn native library from Jetpack. Define WEBGPU_ALLOW_EXPERIMENTAL_APIS to opt-in.")]]
    #else
        #define WGPU_EXPERIMENTAL_API
    #endif
#endif

#include <webgpu/webgpu.h>

#ifdef __cplusplus
extern "C" {
#endif

// Features that can be explicitly required at library initialization.
typedef enum WGPUWebGpuFeature {
{% for feature_name, feature_id in webgpu_features.items() %}
    WGPUWebGpuFeature_{{ feature_name }} = {{ feature_id }},
{% endfor %}
} WGPUWebGpuFeature;

/**
 * Initializes the Dawn proc table for Android using a getProcAddress function pointer (from WebView).
 * getProcAddress must not be NULL. For bundled Dawn mode, call wgpuInitializeBundledDawn instead.
 */
WGPU_EXPORT bool wgpuInitializeDawnProcs(
    WGPUProcGetProcAddress getProcAddress,
    const int* requiredFeatures,
    size_t requiredFeaturesCount
);

/**
 * Initializes the Dawn proc table using the bundled Dawn shared library (libwebgpu_dawn_shared.so).
 */
WGPU_EXPORT bool wgpuInitializeBundledDawn(
    const int* requiredFeatures,
    size_t requiredFeaturesCount
);

/**
 * Checks if a conditional feature is currently supported and was requested during initialization.
 */
WGPU_EXPORT bool wgpuIsFeatureSupported(int featureId);

{%- macro render_c_function_args(args) %}
    {% for arg in args -%}
        {% if not loop.first %}, {% endif -%}
        {{as_nullability_annotated_cType(arg)}}
    {%- endfor %}
{%- endmacro %}

{%- macro render_c_method_args(this, args) %}
    {{as_cType(this.name)}} {{as_varName(this.name)}}
    {%- if args -%}
        , {{ render_c_function_args(args) }}
    {%- endif %}
{%- endmacro %}

// WebGPU API function declarations annotated with WGPU_CONDITIONAL_API or WGPU_EXPERIMENTAL_API:
{% for (type, methods) in c_methods_sorted_by_parent %}
    {% for method in methods %}
        {% if "art_experimental" in method.json_data.get("tags", []) %}
            WGPU_EXPERIMENTAL_API WGPU_EXPORT {{as_nullability_annotated_cType(method.returns)}} {{as_cMethod(type.name, method.name)}}(
                {{- render_c_method_args(type, method.arguments) -}}
            );
        {% elif "art_conditional" in method.json_data.get("tags", []) %}
            WGPU_CONDITIONAL_API WGPU_EXPORT {{as_nullability_annotated_cType(method.returns)}} {{as_cMethod(type.name, method.name)}}(
                {{- render_c_method_args(type, method.arguments) -}}
            );
        {% endif %}
    {% endfor %}
{% endfor %}

{% for func in by_category["function"] %}
    {% if "art_experimental" in func.json_data.get("tags", []) %}
        WGPU_EXPERIMENTAL_API WGPU_EXPORT {{as_nullability_annotated_cType(func.returns)}} {{as_cMethod(None, func.name)}}(
            {{- render_c_function_args(func.arguments) -}}
        );
    {% elif "art_conditional" in func.json_data.get("tags", []) %}
        WGPU_CONDITIONAL_API WGPU_EXPORT {{as_nullability_annotated_cType(func.returns)}} {{as_cMethod(None, func.name)}}(
            {{- render_c_function_args(func.arguments) -}}
        );
    {% endif %}
{% endfor %}

#ifdef __cplusplus
}
#endif

#endif  // WEBGPU_ANDROID_H_

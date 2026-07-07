package androidx.webgpu.gradle

import com.android.build.api.variant.AndroidComponentsExtension
import com.android.build.api.variant.BuildConfigField
import org.gradle.api.Plugin
import org.gradle.api.Project
import org.jetbrains.kotlin.gradle.tasks.KotlinCompile
import org.gradle.api.provider.Property

import com.android.build.api.instrumentation.AsmClassVisitorFactory
import com.android.build.api.instrumentation.ClassContext
import com.android.build.api.instrumentation.ClassData
import com.android.build.api.instrumentation.InstrumentationParameters
import com.android.build.api.instrumentation.InstrumentationScope
import com.android.build.api.instrumentation.FramesComputationMode
import org.objectweb.asm.ClassVisitor
import org.objectweb.asm.MethodVisitor
import org.objectweb.asm.Opcodes

interface WebGpuInstrumentationParameters : InstrumentationParameters {
    @get:org.gradle.api.tasks.Input
    val useBundled: org.gradle.api.provider.Property<Boolean>
}

abstract class WebGpuClassVisitorFactory : AsmClassVisitorFactory<WebGpuInstrumentationParameters> {
    override fun createClassVisitor(
        classContext: ClassContext,
        nextClassVisitor: ClassVisitor
    ): ClassVisitor {
        return object : ClassVisitor(Opcodes.ASM9, nextClassVisitor) {
            override fun visitMethod(
                access: Int,
                name: String?,
                descriptor: String?,
                signature: String?,
                exceptions: Array<out String>?
            ): MethodVisitor {
                val mv = super.visitMethod(access, name, descriptor, signature, exceptions)
                if (name == "getUseBundledDawn" && descriptor == "()Z") {
                    return object : MethodVisitor(Opcodes.ASM9, mv) {
                        override fun visitCode() {
                            super.visitCode()
                            val useBundled = parameters.get().useBundled.get()
                            if (useBundled) {
                                super.visitInsn(Opcodes.ICONST_1)
                            } else {
                                super.visitInsn(Opcodes.ICONST_0)
                            }
                            super.visitInsn(Opcodes.IRETURN)
                        }
                        
                        override fun visitInsn(opcode: Int) {}
                        override fun visitIntInsn(opcode: Int, operand: Int) {}
                        override fun visitVarInsn(opcode: Int, varIndex: Int) {}
                        override fun visitTypeInsn(opcode: Int, type: String?) {}
                        override fun visitFieldInsn(opcode: Int, owner: String?, name: String?, descriptor: String?) {}
                        override fun visitMethodInsn(opcode: Int, owner: String?, name: String?, descriptor: String?, isInterface: Boolean) {}
                        override fun visitInvokeDynamicInsn(name: String?, descriptor: String?, bootstrapMethodHandle: org.objectweb.asm.Handle?, vararg bootstrapMethodArguments: Any?) {}
                        override fun visitJumpInsn(opcode: Int, label: org.objectweb.asm.Label?) {}
                        override fun visitLabel(label: org.objectweb.asm.Label?) {}
                        override fun visitLdcInsn(value: Any?) {}
                        override fun visitIincInsn(varIndex: Int, increment: Int) {}
                        override fun visitTableSwitchInsn(min: Int, max: Int, dflt: org.objectweb.asm.Label?, vararg labels: org.objectweb.asm.Label?) {}
                        override fun visitLookupSwitchInsn(dflt: org.objectweb.asm.Label?, keys: IntArray?, labels: Array<out org.objectweb.asm.Label>?) {}
                        override fun visitMultiANewArrayInsn(descriptor: String?, numDimensions: Int) {}
                        override fun visitTryCatchBlock(start: org.objectweb.asm.Label?, end: org.objectweb.asm.Label?, handler: org.objectweb.asm.Label?, type: String?) {}
                        override fun visitLocalVariable(name: String?, descriptor: String?, signature: String?, start: org.objectweb.asm.Label?, end: org.objectweb.asm.Label?, index: Int) {}
                        override fun visitLineNumber(line: Int, start: org.objectweb.asm.Label?) {}
                        
                        override fun visitMaxs(maxStack: Int, maxLocals: Int) {
                            super.visitMaxs(1, 0)
                        }
                    }
                }
                return mv
            }
        }
    }

    override fun isInstrumentable(classData: ClassData): Boolean {
        return classData.className.contains("WebGpuUtils")
    }
}


abstract class WebGpuExtension {
    abstract val useBundledDawn: Property<Boolean>
}

abstract class GenerateWebGpuConfigTask : org.gradle.api.DefaultTask() {
    @get:org.gradle.api.tasks.Input
    abstract val useBundled: org.gradle.api.provider.Property<Boolean>

    @get:org.gradle.api.tasks.OutputDirectory
    abstract val outputDir: org.gradle.api.file.DirectoryProperty

    @org.gradle.api.tasks.TaskAction
    fun execute() {
        val out = outputDir.get().asFile
        val pkgDir = java.io.File(out, "androidx/webgpu")
        pkgDir.mkdirs()
        java.io.File(pkgDir, "BundledDawnConfiguration.java").writeText(
            """
            package androidx.webgpu;
            public class BundledDawnConfiguration {
                public static final boolean USE_BUNDLED_DAWN = ${useBundled.get()};
            }
            """.trimIndent()
        )
    }
}

class WebGpuPlugin : Plugin<Project> {
    override fun apply(project: Project) {
        val extension = project.extensions.create("webgpu", WebGpuExtension::class.java)

        val configureVariants = {
            val androidComponents = project.extensions.getByType(AndroidComponentsExtension::class.java)
            androidComponents.beforeVariants(androidComponents.selector().all()) {
                val useBundled = extension.useBundledDawn.getOrElse(false)
                if (useBundled) {
                    val android = project.extensions.findByName("android") as? com.android.build.gradle.BaseExtension
                    val cmake = android?.defaultConfig?.externalNativeBuild?.cmake
                    if (cmake != null) {
                        cmake.cppFlags("-DWEBGPU_ALLOW_CONDITIONAL_APIS")
                        if (!cmake.arguments.contains("-DCMAKE_CXX_FLAGS=-DWEBGPU_ALLOW_CONDITIONAL_APIS")) {
                            cmake.arguments.add("-DCMAKE_CXX_FLAGS=-DWEBGPU_ALLOW_CONDITIONAL_APIS")
                        }
                        
                        cmake.cppFlags("-DWEBGPU_ALLOW_EXPERIMENTAL_APIS")
                        if (!cmake.arguments.contains("-DCMAKE_CXX_FLAGS=-DWEBGPU_ALLOW_EXPERIMENTAL_APIS")) {
                            cmake.arguments.add("-DCMAKE_CXX_FLAGS=-DWEBGPU_ALLOW_EXPERIMENTAL_APIS")
                        }
                    }
                }
            }

            androidComponents.onVariants(androidComponents.selector().all()) { variant ->
                val useBundled = extension.useBundledDawn.getOrElse(false)

                if (useBundled) {
                    variant.instrumentation.transformClassesWith(
                        WebGpuClassVisitorFactory::class.java,
                        InstrumentationScope.ALL
                    ) { params ->
                        params.useBundled.set(useBundled)
                    }
                    variant.instrumentation.setAsmFramesComputationMode(
                        FramesComputationMode.COMPUTE_FRAMES_FOR_INSTRUMENTED_METHODS
                    )
                }

                variant.buildConfigFields.put(
                    "USE_BUNDLED_DAWN",
                    BuildConfigField("boolean", useBundled.toString(), "Injected by WebGpuPlugin")
                )

                if (useBundled) {
                    variant.packaging.jniLibs.pickFirsts.add("**/libwebgpu_c_bundled.so")
                    variant.packaging.jniLibs.excludes.add("**/libwebgpu_jni.so")
                    variant.packaging.jniLibs.excludes.add("**/libwebgpu_dawn_shared.so")
                } else {
                    variant.packaging.jniLibs.pickFirsts.add("**/libwebgpu_jni.so")
                    variant.packaging.jniLibs.excludes.add("**/libwebgpu_c_bundled.so")
                    variant.packaging.jniLibs.excludes.add("**/libwebgpu_dawn_shared.so")
                }

                val taskProvider = project.tasks.register("generateWebGpuConfig${variant.name.replaceFirstChar { it.uppercase() }}", GenerateWebGpuConfigTask::class.java) { task ->
                    task.useBundled.set(useBundled)
                }
                variant.sources.java?.addGeneratedSourceDirectory(taskProvider, GenerateWebGpuConfigTask::outputDir)
                project.tasks.whenTaskAdded { task ->
                    if (task.name == "compile${variant.name.replaceFirstChar { it.uppercase() }}Kotlin") {
                        task.dependsOn(taskProvider)
                        (task as? org.jetbrains.kotlin.gradle.tasks.KotlinCompile)?.source(taskProvider)
                    }
                }
            }
        }

        project.pluginManager.withPlugin("com.android.library") { configureVariants() }
        project.pluginManager.withPlugin("com.android.application") { configureVariants() }

        project.afterEvaluate {
            val useBundled = extension.useBundledDawn.getOrElse(false)
            if (useBundled) {
                project.tasks.withType(KotlinCompile::class.java).configureEach { task ->
                    val args = task.kotlinOptions.freeCompilerArgs.toMutableList()
                    if (!args.contains("-opt-in=androidx.webgpu.ConditionalApi")) {
                        args.add("-opt-in=androidx.webgpu.ConditionalApi")
                    }
                    if (!args.contains("-opt-in=androidx.webgpu.ExperimentalWebGpuApi")) {
                        args.add("-opt-in=androidx.webgpu.ExperimentalWebGpuApi")
                    }
                    task.kotlinOptions.freeCompilerArgs = args
                }
            }
        }
    }
}

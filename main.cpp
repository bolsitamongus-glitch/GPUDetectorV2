#include <mod/amlmod.h>
#include <mod/logger.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

MYMOD(net.dynamiclighting.gpudetector, GPU Detector, 0.1, DynamicLighting)
NEEDGAME(com.rockstargames.gtasa)

static EGLBoolean (*orig_eglSwapBuffers)(EGLDisplay, EGLSurface) = nullptr;
static bool g_done = false;
static int g_fileTries = 0;

static void WriteReport()
{
    if (eglGetCurrentContext() == EGL_NO_CONTEXT) return;

    const char* renderer = (const char*)glGetString(GL_RENDERER);
    const char* version = (const char*)glGetString(GL_VERSION);
    // Sin contexto valido, o contexto OpenGL ES 1.x: se reintenta en otro frame
    if (!renderer || !version || strstr(version, "OpenGL ES-C")) return;

    char path[512];
    snprintf(path, sizeof(path), "%s/gpudetector.log", aml->GetAndroidDataPath());
    FILE* out = fopen(path, "w");
    if (!out)
    {
        logger->Error("No se pudo crear %s", path);
        if (++g_fileTries >= 5) g_done = true; // reintenta hasta 5 frames
        return;
    }
    g_done = true;

    fprintf(out, "GL_RENDERER: %s\n", renderer);
    fprintf(out, "GL_VENDOR: %s\n", (const char*)glGetString(GL_VENDOR));
    fprintf(out, "GL_VERSION: %s\n", version);
    fprintf(out, "GLSL: %s\n", (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION));

    GLint v[2] = {0, 0};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, v);             fprintf(out, "MAX_TEXTURE_SIZE: %d\n", v[0]);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, v);        fprintf(out, "MAX_RENDERBUFFER_SIZE: %d\n", v[0]);
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, v);      fprintf(out, "MAX_TEXTURE_UNITS: %d\n", v[0]);
    glGetIntegerv(GL_MAX_VARYING_VECTORS, v);          fprintf(out, "MAX_VARYING_VECTORS: %d\n", v[0]);
    glGetIntegerv(GL_MAX_FRAGMENT_UNIFORM_VECTORS, v); fprintf(out, "MAX_FRAGMENT_UNIFORMS: %d\n", v[0]);

    GLint range[2] = {0, 0}, precision = 0;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &precision);
    fprintf(out, "FRAGMENT_HIGHP: rango %d/%d, precision %d\n", range[0], range[1], precision);

    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    // En ES 3.x las texturas de profundidad son parte del nucleo
    bool depth = strncmp(version, "OpenGL ES 3", 11) == 0
              || (ext && strstr(ext, "GL_OES_depth_texture"));
    fprintf(out, "DEPTH_TEXTURE: %s\n", depth ? "si" : "no");
    fprintf(out, "EXTENSIONES:\n");
    for (const char* p = ext; p && *p; )
    {
        size_t n = strcspn(p, " ");
        if (n) fprintf(out, "  %.*s\n", (int)n, p);
        p += n;
        while (*p == ' ') ++p;
    }

    // Perfil: se lee y se registra, todavia no aplica efectos
    snprintf(path, sizeof(path), "%s/gpu_profile.ini", aml->GetAndroidDataPath());
    FILE* ini = fopen(path, "r");
    if (ini)
    {
        fprintf(out, "PERFIL:\n");
        char line[256];
        while (fgets(line, sizeof(line), ini))
            if (line[0] != ';' && strchr(line, '=')) fprintf(out, "  %s", line);
        fclose(ini);
    }
    else fprintf(out, "PERFIL: no encontrado en %s\n", path);

    fclose(out);
    logger->Info("Informe de GPU escrito en %s", aml->GetAndroidDataPath());
}

static EGLBoolean HookOf_eglSwapBuffers(EGLDisplay dpy, EGLSurface surface)
{
    if (!g_done) WriteReport(); // hilo que tiene el contexto grafico
    return orig_eglSwapBuffers(dpy, surface);
}

ON_MOD_LOAD()
{
    logger->SetTag("GPUDetector");
    void* egl = dlopen("libEGL.so", RTLD_NOW);
    void* swap = egl ? dlsym(egl, "eglSwapBuffers") : nullptr;
    if (!swap) { logger->Error("No se encontro eglSwapBuffers"); return; }

    if (aml->Hook(swap, (void*)&HookOf_eglSwapBuffers, (void**)&orig_eglSwapBuffers))
        logger->Info("Gancho instalado");
    else
        logger->Error("Fallo al instalar el gancho");
}

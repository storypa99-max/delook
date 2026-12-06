#include <mod/amlmod.h>
#include <mod/logger.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

MYMOD(net.rusjj.delook, DELook, 1.0, you)

static const char* VS = R"(
attribute vec2 aPos;
varying vec2 vUV;
void main() {
    vUV = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
})";

static const char* FS = R"(
precision mediump float;
varying vec2 vUV;
uniform sampler2D uScene;
uniform vec2 uTexel;

vec3 sampleBloom(vec2 uv) {
    vec3 sum = vec3(0.0);
    for (int x = -2; x <= 2; x++)
        for (int y = -2; y <= 2; y++) {
            vec3 c = texture2D(uScene, uv + vec2(float(x), float(y)) * uTexel * 3.0).rgb;
            sum += max(c - 0.65, 0.0);
        }
    return sum / 25.0;
}

void main() {
    vec3 col = texture2D(uScene, vUV).rgb;
    col += sampleBloom(vUV) * 1.4;
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    col *= mix(vec3(0.92, 0.98, 1.06), vec3(1.10, 1.02, 0.88), smoothstep(0.2, 0.8, lum));
    col = mix(vec3(lum), col, 1.25);
    col = clamp(col, 0.0, 1.0);
    col = mix(col, col * col * (3.0 - 2.0 * col), 0.45);
    col = pow(col * 1.05, vec3(0.95));
    vec2 d = vUV - 0.5;
    col *= 1.0 - dot(d, d) * 0.9;
    gl_FragColor = vec4(col, 1.0);
})";

static GLuint prog = 0, tex = 0, vbo = 0;
static int texW = 0, texH = 0;

static GLuint Compile(GLenum type, const char* src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; glGetShaderInfoLog(s, 512, nullptr, log); logger->Error("Shader: %s", log); }
    return s;
}

static void InitGL()
{
    prog = glCreateProgram();
    glAttachShader(prog, Compile(GL_VERTEX_SHADER, VS));
    glAttachShader(prog, Compile(GL_FRAGMENT_SHADER, FS));
    glBindAttribLocation(prog, 0, "aPos");
    glLinkProgram(prog);

    const float quad[] = { -1,-1,  1,-1,  -1,1,  1,1 };
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

    glGenTextures(1, &tex);
}

static void ApplyPostFX(EGLDisplay dpy, EGLSurface surf)
{
    EGLint w = 0, h = 0;
    eglQuerySurface(dpy, surf, EGL_WIDTH, &w);
    eglQuerySurface(dpy, surf, EGL_HEIGHT, &h);
    if (w <= 0 || h <= 0) return;
    if (!prog) InitGL();

    GLint oldProg, oldTex, oldBuf;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProg);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTex);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuf);
    GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST);

    glBindTexture(GL_TEXTURE_2D, tex);
    if (w != texW || h != texH)
    {
        glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, w, h, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        texW = w; texH = h;
    }
    else glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, w, h);
    glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog, "uScene"), 0);
    glUniform2f(glGetUniformLocation(prog, "uTexel"), 1.0f / w, 1.0f / h);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(0);

    glUseProgram(oldProg);
    glBindTexture(GL_TEXTURE_2D, oldTex);
    glBindBuffer(GL_ARRAY_BUFFER, oldBuf);
    if (blend) glEnable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
}

static EGLBoolean (*eglSwapBuffers_orig)(EGLDisplay, EGLSurface) = nullptr;
static EGLBoolean eglSwapBuffers_hook(EGLDisplay dpy, EGLSurface surf)
{
    ApplyPostFX(dpy, surf);
    return eglSwapBuffers_orig(dpy, surf);
}

extern "C" void OnModLoad()
{
    logger->SetTag("DELook");
    aml->HookPLT((void*)eglSwapBuffers, (void*)eglSwapBuffers_hook, (void**)&eglSwapBuffers_orig);
}

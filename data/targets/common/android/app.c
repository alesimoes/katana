/* Android shell: a native activity that paints the window and shows the text of platform_describe() */
#include <android/log.h>
#include <android/native_activity.h>
#include <jni.h>
#include <stddef.h>
#include <stdint.h>

size_t platform_describe(char *buf, size_t size);

static void on_window(ANativeActivity *a, ANativeWindow *w) {
    (void)a;
    ANativeWindow_Buffer b;
    ANativeWindow_setBuffersGeometry(w, 0, 0, WINDOW_FORMAT_RGBX_8888);
    if (ANativeWindow_lock(w, &b, NULL) != 0) return;
    for (int y = 0; y < b.height; y++) {
        uint32_t *line = (uint32_t *)b.bits + (size_t)y * (size_t)b.stride;
        for (int x = 0; x < b.width; x++) line[x] = 0xff5a3c1eu;      /* 0xAABBGGRR */
    }
    ANativeWindow_unlockAndPost(w);
}

/* android.widget.Toast.makeText(activity, text, LENGTH_LONG).show(); this runs on the main thread */
static void toast(ANativeActivity *a, const char *text) {
    JNIEnv *e = a->env;
    jclass c = (*e)->FindClass(e, "android/widget/Toast");
    jmethodID make = c ? (*e)->GetStaticMethodID(e, c, "makeText",
        "(Landroid/content/Context;Ljava/lang/CharSequence;I)Landroid/widget/Toast;") : NULL;
    jmethodID show = c ? (*e)->GetMethodID(e, c, "show", "()V") : NULL;
    if (make && show) {
        jobject t = (*e)->CallStaticObjectMethod(e, c, make, a->clazz, (*e)->NewStringUTF(e, text), 1);
        if (t && !(*e)->ExceptionCheck(e)) (*e)->CallVoidMethod(e, t, show);
    }
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e);
}

JNIEXPORT void ANativeActivity_onCreate(ANativeActivity *a, void *state, size_t size) {
    (void)state;
    (void)size;
    char text[64];
    a->callbacks->onNativeWindowCreated = on_window;
    if (!platform_describe(text, sizeof text)) return;
    __android_log_print(ANDROID_LOG_INFO, "@NAME@", "%s", text);
    toast(a, text);
}

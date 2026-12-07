package org.captain.classic

import android.content.res.Configuration
import android.os.Bundle
import android.view.ViewGroup
import android.widget.RelativeLayout
import org.libsdl.app.SDLActivity

/** SDL owns its Surface and render thread; Android owns the touch/text layer. */
class ClassicActivity : SDLActivity() {
    private var touchOverlay: TouchOverlayView? = null
    private var bridgeReady = false
    private var resumed = false

    override fun getLibraries(): Array<String> = arrayOf("SDL2", "classic_android")

    override fun getMainFunction(): String = "SDL_main"

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // SDLActivity leaves no layout when native library loading failed.
        val root = mLayout ?: return
        val languageTag = when (intent.getStringExtra("language")) {
            "en" -> "en"
            "ja" -> "ja"
            else -> "ar"
        }
        val language = when (languageTag) {
            "en" -> 0
            "ja" -> 2
            else -> 1
        }
        val mode = intent.getIntExtra("layout_mode", 0).takeIf { it in 0..2 } ?: 0
        val logicalText = String(nativeLogicalText(language), Charsets.UTF_8)
        val overlay = TouchOverlayView(
            this, logicalText, languageTag, mode,
            intent.getBooleanExtra("left_handed", false)
        )
        touchOverlay = overlay
        root.addView(overlay, RelativeLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT
        ))
        bridgeReady = true
        overlay.requestApplyInsets()
    }

    override fun onResume() {
        super.onResume()
        resumed = true
        if (bridgeReady) nativeSetActive(resumed && hasWindowFocus())
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (bridgeReady) {
            if (!resumed || !hasFocus) touchOverlay?.releaseAllPointers()
            nativeSetActive(resumed && hasFocus)
        }
    }

    override fun onPause() {
        resumed = false
        if (bridgeReady) {
            touchOverlay?.releaseAllPointers()
            nativeSetActive(false)
        }
        super.onPause()
    }

    override fun onDestroy() {
        resumed = false
        if (bridgeReady) {
            touchOverlay?.releaseAllPointers()
            nativeSetActive(false)
            bridgeReady = false
        }
        super.onDestroy()
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        touchOverlay?.refreshLayout()
    }

    private external fun nativeSetActive(active: Boolean): Unit
    private external fun nativeLogicalText(language: Int): ByteArray
}

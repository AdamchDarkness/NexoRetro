package org.nexoretro.app;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/**
 * La fenêtre de Nexo Retro sous Android.
 *
 * Tout le travail est fait par SDLActivity (la classe de SDL) : elle crée la
 * surface de dessin, transmet l'écran tactile, les manettes et le son, puis
 * charge libSDL3.so et libmain.so (notre C++) et appelle leur main().
 */
public class NexoActivity extends SDLActivity {

    // Le dernier lien nexoretro:// reçu (QR code d'un salon), en attente
    // que le C++ le lise (NexoBridge.takeLink).
    static volatile String pendingLink;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        // Pendant une partie, l'écran ne doit pas se mettre en veille.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        keepLink(getIntent());
    }

    // L'appli déjà ouverte reçoit le lien ici (une seule fenêtre : singleInstance).
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        keepLink(intent);
    }

    private static void keepLink(Intent intent) {
        if (intent == null || !Intent.ACTION_VIEW.equals(intent.getAction()))
            return;
        Uri data = intent.getData();
        if (data != null && "nexoretro".equals(data.getScheme()))
            pendingLink = data.toString();
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "main"};
    }
}

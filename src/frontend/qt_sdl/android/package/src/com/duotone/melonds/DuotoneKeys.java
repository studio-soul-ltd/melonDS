// The account's session on Android (AccountKeysAndroid.cpp, JNI): a file in the app's folder that no backup and no move
// to another phone takes along, encrypted with a key that the Android Keystore makes and never gives out.
//
// The key belongs to this installation. When it is gone (the app installed again, the lock screen's reset on some
// phones) the file can't be read any more, and the player connects again. Nothing here ever throws or
// logs what it holds.
package com.duotone.melonds;

import android.content.Context;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.KeyStore;
import java.util.Arrays;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

public final class DuotoneKeys
{
    private static final String Store = "AndroidKeyStore";
    private static final String Way = "AES/GCM/NoPadding";
    private static final int IvBytes = 12, TagBits = 128;   // (GCM's own: what the Keystore uses)

    private DuotoneKeys() { }

    private static File file(Context ctx, String entry)
    {
        return new File(ctx.getNoBackupFilesDir(), entry.replaceAll("[^A-Za-z0-9]", "_") + ".key");
    }

    // The entry's key; null: there is none (and make is false)
    private static SecretKey key(String entry, boolean make) throws Exception
    {
        final KeyStore store = KeyStore.getInstance(Store);
        store.load(null);
        final SecretKey had = (SecretKey) store.getKey(entry, null);
        if (had != null || !make) return had;
        final KeyGenerator maker = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, Store);
        maker.init(new KeyGenParameterSpec.Builder(entry, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build());
        return maker.generateKey();
    }

    // The file: the IV, then the encrypted session
    static boolean save(Context ctx, String entry, String session)
    {
        forget(ctx, entry);   // (a new key each time: one that went bad is not used again)
        try
        {
            final Cipher cipher = Cipher.getInstance(Way);
            cipher.init(Cipher.ENCRYPT_MODE, key(entry, true));
            final byte[] iv = cipher.getIV(), sealed = cipher.doFinal(session.getBytes(StandardCharsets.UTF_8));
            final byte[] all = Arrays.copyOf(iv, IvBytes + sealed.length);
            System.arraycopy(sealed, 0, all, IvBytes, sealed.length);
            Files.write(file(ctx, entry).toPath(), all);
            return session.equals(read(ctx, entry));
        }
        catch (Exception e) { forget(ctx, entry); return false; }
    }

    // "": there is none; null: there is one, but it can't be read
    static String read(Context ctx, String entry)
    {
        try
        {
            final File f = file(ctx, entry);
            if (!f.exists()) return "";
            final SecretKey key = key(entry, false);
            if (key == null) return null;
            final byte[] all = Files.readAllBytes(f.toPath());
            final Cipher cipher = Cipher.getInstance(Way);
            cipher.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(TagBits, all, 0, IvBytes));
            return new String(cipher.doFinal(all, IvBytes, all.length - IvBytes), StandardCharsets.UTF_8);
        }
        catch (Exception e) { return null; }
    }

    static void forget(Context ctx, String entry)
    {
        file(ctx, entry).delete();
        try
        {
            final KeyStore store = KeyStore.getInstance(Store);
            store.load(null);
            store.deleteEntry(entry);
        }
        catch (Exception e) { }
    }
}

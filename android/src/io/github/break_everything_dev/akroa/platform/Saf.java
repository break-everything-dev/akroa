// SPDX-License-Identifier: MIT
package io.github.break_everything_dev.akroa.platform;

import android.content.Context;
import android.content.Intent;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.util.Log;

import java.io.FileNotFoundException;
import java.util.ArrayList;

/**
 * Storage Access Framework documents for modules/platform/src/android/
 * SafDocuments (ADR-027). Called from Qt's worker threads; stateless.
 *
 * list() and stat() answer a String[]: status ("ok", "missing", "denied",
 * "failed"), message, then rows of document URI, display name, MIME type,
 * size and last-modified ms ("" when the provider does not know).
 * One query per directory fetches every child's attributes at once.
 */
public final class Saf
{
    private static final String TAG = "AkroaStorage";
    private static final String[] COLUMNS = { Document.COLUMN_DOCUMENT_ID,
                                              Document.COLUMN_DISPLAY_NAME,
                                              Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE,
                                              Document.COLUMN_LAST_MODIFIED };
    private static final int FD_MISSING = -1;
    private static final int FD_DENIED = -2;
    private static final int FD_FAILED = -3;

    private Saf() { }

    public static String[] list(Context context, String uriString)
    {
        try {
            final Uri uri = Uri.parse(uriString);
            final String parentId = documentIdOf(context, uri);
            final Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(uri, parentId);
            final ArrayList<String> out = header("ok", "");
            try (Cursor cursor = context.getContentResolver().query(children, COLUMNS, null, null,
                                                                    null)) {
                if (cursor == null)
                    return status("failed", "the provider returned nothing");
                while (cursor.moveToNext())
                    appendRow(out, DocumentsContract.buildDocumentUriUsingTree(uri,
                                                                              cursor.getString(0)),
                              cursor);
            }
            return out.toArray(new String[0]);
        } catch (SecurityException e) {
            return status("denied", String.valueOf(e.getMessage()));
        } catch (RuntimeException e) {
            return failure(e);
        }
    }

    public static String[] stat(Context context, String uriString)
    {
        try {
            final Uri uri = documentUriOf(context, Uri.parse(uriString));
            try (Cursor cursor = context.getContentResolver().query(uri, COLUMNS, null, null,
                                                                    null)) {
                if (cursor == null || !cursor.moveToFirst())
                    return status("missing", "no such document");
                final ArrayList<String> out = header("ok", "");
                appendRow(out, uri, cursor);
                return out.toArray(new String[0]);
            }
        } catch (SecurityException e) {
            return status("denied", String.valueOf(e.getMessage()));
        } catch (RuntimeException e) {
            return failure(e);
        }
    }

    /** A detached file descriptor (the caller closes it), or FD_* < 0. */
    public static int openFd(Context context, String uriString, String mode)
    {
        try {
            final Uri uri = documentUriOf(context, Uri.parse(uriString));
            final ParcelFileDescriptor descriptor =
                    context.getContentResolver().openFileDescriptor(uri, mode);
            return descriptor == null ? FD_FAILED : descriptor.detachFd();
        } catch (FileNotFoundException e) {
            return FD_MISSING;
        } catch (SecurityException e) {
            Log.w(TAG, "access denied: " + e.getMessage());
            return FD_DENIED;
        } catch (RuntimeException e) {
            Log.w(TAG, "open failed: " + e);
            return FD_FAILED;
        }
    }

    /** Export only: a new document in a picked folder, or null. */
    public static String createDocument(Context context, String folderUri, String mimeType,
                                        String displayName)
    {
        try {
            final Uri parent = documentUriOf(context, Uri.parse(folderUri));
            final Uri created = DocumentsContract.createDocument(context.getContentResolver(),
                                                                 parent, mimeType, displayName);
            return created == null ? null : created.toString();
        } catch (FileNotFoundException | RuntimeException e) {
            Log.w(TAG, "cannot create a document: " + e);
            return null;
        }
    }

    /** Export only: removes a document that createDocument() made. */
    public static boolean deleteDocument(Context context, String documentUri)
    {
        try {
            return DocumentsContract.deleteDocument(context.getContentResolver(),
                                                    Uri.parse(documentUri));
        } catch (FileNotFoundException | RuntimeException e) {
            Log.w(TAG, "cannot delete a document: " + e);
            return false;
        }
    }

    /** Rows of URI and access ("r", "w" or "rw") of every grant kept for the app. */
    public static String[] persistedGrants(Context context)
    {
        final ArrayList<String> out = new ArrayList<>();
        for (UriPermission grant : context.getContentResolver().getPersistedUriPermissions()) {
            out.add(grant.getUri().toString());
            out.add((grant.isReadPermission() ? "r" : "") + (grant.isWritePermission() ? "w" : ""));
        }
        return out.toArray(new String[0]);
    }

    /** Gives back what PickerActivity took with takePersistableUriPermission(). */
    public static void releaseGrant(Context context, String uriString, boolean read,
                                    boolean write)
    {
        final int flags = (read ? Intent.FLAG_GRANT_READ_URI_PERMISSION : 0)
                | (write ? Intent.FLAG_GRANT_WRITE_URI_PERMISSION : 0);
        try {
            context.getContentResolver().releasePersistableUriPermission(Uri.parse(uriString),
                                                                         flags);
        } catch (SecurityException e) {
            Log.w(TAG, "cannot give back access: " + e.getMessage());
        }
    }

    /** A tree URI names its root folder; a tree document URI names itself. */
    private static String documentIdOf(Context context, Uri uri)
    {
        return DocumentsContract.isDocumentUri(context, uri)
            ? DocumentsContract.getDocumentId(uri)
            : DocumentsContract.getTreeDocumentId(uri);
    }

    private static Uri documentUriOf(Context context, Uri uri)
    {
        if (DocumentsContract.isDocumentUri(context, uri))
            return uri;
        return DocumentsContract.buildDocumentUriUsingTree(uri,
                                                          DocumentsContract.getTreeDocumentId(uri));
    }

    private static void appendRow(ArrayList<String> out, Uri document, Cursor cursor)
    {
        out.add(document.toString());
        out.add(textOf(cursor, 1));
        out.add(textOf(cursor, 2));
        out.add(cursor.isNull(3) ? "" : Long.toString(cursor.getLong(3)));
        out.add(cursor.isNull(4) ? "" : Long.toString(cursor.getLong(4)));
    }

    private static String textOf(Cursor cursor, int column)
    {
        final String text = cursor.isNull(column) ? null : cursor.getString(column);
        return text == null ? "" : text;
    }

    private static ArrayList<String> header(String status, String message)
    {
        final ArrayList<String> out = new ArrayList<>();
        out.add(status);
        out.add(message);
        return out;
    }

    private static String[] status(String status, String message)
    {
        return header(status, message).toArray(new String[0]);
    }

    private static String[] failure(RuntimeException e)
    {
        final String message = String.valueOf(e.getMessage());
        // Providers report a vanished document in different ways.
        final boolean missing = e instanceof IllegalArgumentException
                || message.contains("FileNotFound") || message.contains("not found");
        return status(missing ? "missing" : "failed", message);
    }
}

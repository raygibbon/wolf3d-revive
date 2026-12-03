/* SPDX-License-Identifier: GPL-2.0-only
 * Adapted from RiftDeck, reused with the author’s GPL-2.0-compatible permission. */
package com.gibbyte.wolf3drevive;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Rect;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Toast;

/** Drag normalized control centers on a landscape preview. */
final class TouchLayoutView extends View {
    private TouchLayout layout;
    private boolean menu;
    private int count() { return menu ? 3 : TouchLayout.NAMES.length; }
    void setLayout(TouchLayout value, boolean isMenu) { layout = value; menu = isMenu; held = selected = -1; invalidate(); }
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int held = -1, oldX, oldY;
    private int selected = -1, previewOpacity = 35;
    private float previewSize = 1.0f;
    private int skin = 0;
    private final Bitmap atlas;
    interface SelectionListener { void onSelected(int index); }
    private SelectionListener selectionListener;
    private static final float[] RADII = {.125f, .085f, .070f, .042f, .050f, .125f};
    TouchLayoutView(Context context, TouchLayout layout) { super(context); this.layout = layout; Bitmap image = null; try { image = BitmapFactory.decodeStream(context.getAssets().open("controller-icons.png")); } catch (java.io.IOException ignored) { } atlas = image; }
    void setSkin(int value) { skin = value == 1 ? 1 : 0; invalidate(); }
    void setSelectionListener(SelectionListener listener) { selectionListener = listener; }
    int selected() { return selected; }
    void select(int index) {
        if (index < 0 || index >= count()) return;
        selected = index; if (selectionListener != null) selectionListener.onSelected(index); invalidate();
    }
    void setPreviewOpacity(int opacity) { previewOpacity = Math.max(5, Math.min(100, opacity)); invalidate(); }
    void setPreviewSize(int size) { previewSize = Math.max(50, Math.min(200, size)) / 100f; invalidate(); }
    private float[] geometry(float w, float h) {
        int count = count();
        float[] circles = new float[count * 3];
        float unit = Math.min(w, h) * previewSize * layout.globalScale / 100f;
        for (int i = 0; i < count; i++) {
            float r = Math.min(unit * RADII[i] * layout.scale[i] / 100f, Math.min(w, h) * .5f);
            circles[i*3] = Math.max(r, Math.min(w-r, layout.x[i] * w / 1000f));
            circles[i*3+1] = Math.max(r, Math.min(h-r, layout.y[i] * h / 1000f));
            circles[i*3+2] = r;
        }
        return circles;
    }
    boolean validLayout() {
        float[] circles = geometry(getWidth(), getHeight());
        if (getWidth() <= 0 || getHeight() <= 0) return false;
        for (int i = 0; i < count(); i++) if (layout.active(i, menu))
            for (int j = i + 1; j < count(); j++) if (layout.active(j, menu)) {
                float dx = circles[i*3] - circles[j*3], dy = circles[i*3+1] - circles[j*3+1];
                float sum = circles[i*3+2] + circles[j*3+2];
                if (dx*dx + dy*dy < sum*sum*.5625f) return false;
            }
        return true;
    }
    @Override protected void onMeasure(int widthSpec, int heightSpec) {
        int width = MeasureSpec.getSize(widthSpec);
        setMeasuredDimension(width, resolveSize(Math.max(160, width * 9 / 16), heightSpec));
    }
    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas); canvas.drawColor(Color.rgb(32, 36, 42));
        float w = getWidth(), h = getHeight();
        float[] circles = geometry(w, h); if (circles == null) return;
        paint.setTextAlign(Paint.Align.CENTER);
        for (int i = 0; i < count(); i++) {
            float x = circles[i*3], y = circles[i*3+1], r = circles[i*3+2];
            int alpha = 255 * previewOpacity * Math.max(5, Math.min(100, layout.opacity[i])) / 10000;
            if (!layout.enabled[i]) alpha = Math.max(20, alpha / 3);
            paint.setStyle(Paint.Style.FILL); paint.setColor(Color.argb(alpha, 24, 30, 36));
            canvas.drawCircle(x, y, r, paint);
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(i == selected ? 3 : 1.5f);
            paint.setColor(i == selected ? Color.rgb(151, 210, 247) : Color.argb(alpha, 225, 235, 240));
            canvas.drawCircle(x, y, r, paint);
            paint.setStyle(Paint.Style.FILL);
            if (i == 0 || i == 5) {
                paint.setColor(Color.argb(alpha, 225, 235, 240)); paint.setStyle(Paint.Style.STROKE);
                if (menu) {
                    for (int direction = 0; direction < 4; direction++) {
                        canvas.save(); canvas.rotate(direction * 90, x, y);
                        canvas.drawLine(x-r*.21f,y-r*.48f,x,y-r*.72f,paint);
                        canvas.drawLine(x,y-r*.72f,x+r*.21f,y-r*.48f,paint); canvas.restore();
                    }
                } else canvas.drawCircle(x, y, r * .24f, paint);
            } else if (atlas != null) {
                int[] icons = {-1, 0, 1, 2, 3};
                int icon = menu ? (i == 1 ? 4 : 5) : icons[i]; float size = r * 1.1f;
                paint.setColor(Color.WHITE); paint.setAlpha(alpha);
                canvas.drawBitmap(atlas, new Rect(icon * 48, 0, (icon + 1) * 48, 48),
                    new RectF(x - size * .5f, y - size * .5f, x + size * .5f, y + size * .5f), paint);
            } else {
                paint.setTextSize(Math.max(8, Math.min(16, r * .32f)));
                paint.setColor(Color.argb(alpha, 225, 235, 240)); canvas.drawText(TouchLayout.LABELS[i], x, y + paint.getTextSize() * .35f, paint);
            }
        }
    }
    @Override public boolean onTouchEvent(MotionEvent event) {
        float w = getWidth(), h = getHeight(); if (w <= 0 || h <= 0) return false;
        float[] circles = geometry(w, h); if (circles == null) return false;
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN) {
            float best = Float.MAX_VALUE; held = -1;
            for (int i = 0; i < count(); i++) {
                float radius = circles[i*3+2], cx = circles[i*3], cy = circles[i*3+1];
                float dx = event.getX() - cx, dy = event.getY() - cy, distance = dx * dx + dy * dy;
                if (distance <= radius * radius * 2.25f && distance <= best) { best = distance; held = i; }
            }
            if (held < 0) return false;
            select(held);
            oldX = layout.x[held]; oldY = layout.y[held];
            getParent().requestDisallowInterceptTouchEvent(true); invalidate(); return true;
        }
        if (held < 0) return false;
        if (event.getActionMasked() == MotionEvent.ACTION_POINTER_DOWN || event.getActionMasked() == MotionEvent.ACTION_POINTER_UP) {
            layout.x[held] = oldX; layout.y[held] = oldY; held = -1;
            getParent().requestDisallowInterceptTouchEvent(false); invalidate(); return true;
        }
        if (event.getActionMasked() == MotionEvent.ACTION_MOVE || event.getActionMasked() == MotionEvent.ACTION_UP) {
            getParent().requestDisallowInterceptTouchEvent(true);
            layout.x[held] = TouchLayout.clamp(Math.round(event.getX() * 1000f / w));
            layout.y[held] = TouchLayout.clamp(Math.round(event.getY() * 1000f / h));
            if (event.getActionMasked() == MotionEvent.ACTION_UP) {
                /* The preview's exact geometry is the authority, so a saved
                   layout cannot disagree with runtime collision checks. */
                if (!validLayout()) {
                    layout.x[held] = oldX; layout.y[held] = oldY;
                    Toast.makeText(getContext(), "Controls are too close together", Toast.LENGTH_SHORT).show();
                }
                held = -1; getParent().requestDisallowInterceptTouchEvent(false);
            }
            invalidate(); return true;
        }
        if (event.getActionMasked() == MotionEvent.ACTION_CANCEL) {
            layout.x[held] = oldX; layout.y[held] = oldY; held = -1;
            getParent().requestDisallowInterceptTouchEvent(false); invalidate(); return true;
        }
        return true;
    }
}

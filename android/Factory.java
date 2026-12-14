package com.abcvalarus.feathergui;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.RectF;
import android.os.Bundle;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;

public final class Factory extends Activity
{
    static
    {
        System.loadLibrary("feather");
    }

    private static native int start();
    private static native int paint(Bitmap surface);
    private static native int event(int kind, int first, int second, int flags);
    private Panel panel;

    @Override public void onCreate(Bundle state)
    {
        super.onCreate(state);
        panel = new Panel(this);
        setContentView(panel);
    }

    @Override protected void onResume()
    {
        super.onResume();
        panel.active = true;
        panel.send(8, 0, 0, 0);
    }

    @Override protected void onPause()
    {
        panel.active = false;
        panel.removeCallbacks(panel);
        panel.scheduled = false;
        panel.send(3, 0, 0, 0);
        super.onPause();
    }

    private static final class Panel extends View implements Runnable
    {
        private final Bitmap surface;
        private final RectF bounds = new RectF();
        private final InputMethodManager keyboard;
        private boolean scheduled, active, editing;
        private float scale = 1;
        private int pointer = -1;

        Panel(Context context)
        {
            super(context);
            int size = start();
            if(size == 0)
                throw new IllegalStateException("FeatherGUI initialization failed");
            surface = Bitmap.createBitmap(size >>> 16, size & 65535, Bitmap.Config.ARGB_8888);
            surface.setHasAlpha(false);
            keyboard = context.getSystemService(InputMethodManager.class);
            setFocusableInTouchMode(true);
            requestFocus();
        }

        /* Resize presentation only. Layout and hit tests stay in logical pixels. */
        @Override protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight)
        {
            scale = Math.min((float)width / surface.getWidth(), (float)height / surface.getHeight());
            float left = (width - surface.getWidth() * scale) / 2;
            float top = (height - surface.getHeight() * scale) / 2;
            bounds.set(left, top, width - left, height - top);
        }

        @Override protected void onDraw(Canvas canvas)
        {
            canvas.drawColor(0xFF202D40);
            canvas.drawBitmap(surface, null, bounds, null);
        }

        private boolean send(int kind, int first, int second, int flags)
        {
            int state = event(kind, first, second, flags);
            if(state < 0)
                return false;
            editing = (state & 1) != 0;
            int regions = paint(surface);
            if(regions < 0)
                throw new IllegalStateException("Cannot lock FeatherGUI surface");
            if(regions > 0)
                invalidate();
            int delay = state >>> 1;
            if(active && delay > 0 && !scheduled)
                scheduled = postDelayed(this, delay);
            if(delay == 0 && scheduled)
            {
                removeCallbacks(this);
                scheduled = false;
            }
            return true;
        }

        @Override public void run()
        {
            scheduled = false;
            if(active)
                send(4, 0, 0, 0);
        }

        @Override public boolean onTouchEvent(MotionEvent motion)
        {
            int kind = motion.getActionMasked();
            if(kind == MotionEvent.ACTION_DOWN)
            {
                pointer = motion.getPointerId(0);
                requestFocus();
            }
            if(kind == MotionEvent.ACTION_CANCEL)
            {
                pointer = -1;
                return send(3, 0, 0, 0);
            }
            int index = motion.findPointerIndex(pointer);
            if(index < 0 || kind == MotionEvent.ACTION_POINTER_DOWN)
                return true;
            if(kind == MotionEvent.ACTION_POINTER_UP)
            {
                if(motion.getActionIndex() != index)
                    return true;
                kind = MotionEvent.ACTION_UP;
            }
            if(kind > MotionEvent.ACTION_MOVE)
                return true;
            int column = (int)Math.floor((motion.getX(index) - bounds.left) / scale);
            int row = (int)Math.floor((motion.getY(index) - bounds.top) / scale);
            send(kind, column, row, 0);
            if(kind == MotionEvent.ACTION_UP)
            {
                pointer = -1;
                if(editing)
                    keyboard.showSoftInput(this, 0);
                else
                    keyboard.hideSoftInputFromWindow(getWindowToken(), 0);
            }
            return true;
        }

        @Override public boolean onGenericMotionEvent(MotionEvent motion)
        {
            if(motion.getActionMasked() != MotionEvent.ACTION_SCROLL)
                return super.onGenericMotionEvent(motion);
            return send(5, (int)((motion.getX() - bounds.left) / scale),
                        (int)((motion.getY() - bounds.top) / scale),
                        -Math.round(motion.getAxisValue(MotionEvent.AXIS_VSCROLL)));
        }

        @Override public boolean onKeyDown(int code, KeyEvent key)
        {
            int flags = (key.isShiftPressed() ? 1 : 0) | (key.isCtrlPressed() ? 2 : 0);
            if(key.isCtrlPressed() && code == KeyEvent.KEYCODE_A)
                return send(6, 'a', 0, flags);
            int character = key.getUnicodeChar();
            if(character >= 32 && character <= 126)
                return send(6, character, 0, flags);
            return send(7, code, 0, flags) || super.onKeyDown(code, key);
        }

        @Override public boolean onCheckIsTextEditor()
        {
            return true;
        }

        @Override public InputConnection onCreateInputConnection(EditorInfo info)
        {
            info.inputType = InputType.TYPE_NULL;
            info.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;
            return new BaseInputConnection(this, false)
            {
                @Override public boolean commitText(CharSequence text, int cursor)
                {
                    for(int offset = 0; offset < text.length(); ++offset)
                    {
                        char value = text.charAt(offset);
                        if(value == '\n')
                            send(7, KeyEvent.KEYCODE_ENTER, 0, 0);
                        else if(value >= 32 && value <= 126)
                            send(6, value, 0, 0);
                    }
                    return true;
                }

                @Override public boolean deleteSurroundingText(int before, int after)
                {
                    for(int index = 0; index < Math.min(before, 1024); ++index)
                        send(7, KeyEvent.KEYCODE_DEL, 0, 0);
                    for(int index = 0; index < Math.min(after, 1024); ++index)
                        send(7, KeyEvent.KEYCODE_FORWARD_DEL, 0, 0);
                    return true;
                }
            };
        }
    }
}

#include "gamepad.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QWindow>

#ifdef HAVE_SDL3
#include <SDL3/SDL.h>

Gamepad::Gamepad(QObject *parent) : QObject(parent) {
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) return;
    // SDL has no event a Qt loop can wait on. Look once a second until there is
    // a controller, then at frame rate, and not at all in the background.
    connect(&m_timer, &QTimer::timeout, this, &Gamepad::poll);
    m_timer.start(1000);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s == Qt::ApplicationActive) m_timer.start(m_pad ? 16 : 1000); else m_timer.stop();
    });
}

Gamepad::~Gamepad() { if (m_pad) SDL_CloseGamepad(m_pad); SDL_QuitSubSystem(SDL_INIT_GAMEPAD); }

void Gamepad::poll() {
    static const QHash<int, int> keys{{SDL_GAMEPAD_BUTTON_SOUTH, Qt::Key_Return}, {SDL_GAMEPAD_BUTTON_EAST, Qt::Key_Escape}, {SDL_GAMEPAD_BUTTON_NORTH, Qt::Key_Slash},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, Qt::Key_PageUp}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, Qt::Key_PageDown}, {SDL_GAMEPAD_BUTTON_DPAD_UP, Qt::Key_Up},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, Qt::Key_Down}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, Qt::Key_Left}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, Qt::Key_Right}};
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_GAMEPAD_ADDED && !m_pad) {
            m_pad = SDL_OpenGamepad(e.gdevice.which);
            m_timer.start(16);
            emit connectedChanged();
        } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED && m_pad && SDL_GetGamepadID(m_pad) == e.gdevice.which) {
            SDL_CloseGamepad(m_pad);
            m_pad = nullptr;
            m_held = 0;
            m_timer.start(1000);
            emit connectedChanged();
        } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            if (const int k = keys.value(e.gbutton.button)) press(k);
        }
    }
    if (!m_pad) return;
    // Directions repeat while held, from the pad or the stick.
    const auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(m_pad, b); };
    const int x = SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFTY);
    const bool pad = down(SDL_GAMEPAD_BUTTON_DPAD_UP) || down(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || down(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    int now = 0;
    if (down(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -18000) now = Qt::Key_Up;
    else if (down(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 18000) now = Qt::Key_Down;
    else if (down(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -18000) now = Qt::Key_Left;
    else if (down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 18000) now = Qt::Key_Right;
    const qint64 t = QDateTime::currentMSecsSinceEpoch();
    if (now != m_held) {
        m_held = now;
        m_repeatAt = t + 380;
        if (now && !pad) press(now);
    } else if (now && t >= m_repeatAt) {
        m_repeatAt = t + 90;
        press(now);
    }
}

void Gamepad::press(int key) {
    QWindow *w = QGuiApplication::focusWindow();
    if (!w) return;
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease})
        QCoreApplication::postEvent(w, new QKeyEvent(type, key, Qt::NoModifier, key == Qt::Key_Slash ? QStringLiteral("/") : QString()));
}
#else
Gamepad::Gamepad(QObject *parent) : QObject(parent) {}
Gamepad::~Gamepad() = default;
void Gamepad::poll() {}
void Gamepad::press(int) {}
#endif

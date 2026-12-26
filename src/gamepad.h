// Turns a game controller into arrow keys, so the whole app works from the sofa.
#pragma once
#include <QObject>
#include <QTimer>

class QWindow;

class Gamepad : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
public:
    explicit Gamepad(QObject *parent = nullptr);
    ~Gamepad() override;
    bool connected() const { return m_pad; }
signals:
    void connectedChanged();
private:
    void poll();
    void press(int key);
    QTimer m_timer;
    struct SDL_Gamepad *m_pad = nullptr;
    int m_held = 0;
    qint64 m_repeatAt = 0;
};

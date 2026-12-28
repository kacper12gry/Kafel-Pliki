#pragma once

#include <QByteArray>
#include <QObject>
#include <QSocketNotifier>
#include <QStringList>

#include <memory>
#include <sys/types.h>

// Program na pseudoterminalu.
class Pty : public QObject
{
    Q_OBJECT
public:
    explicit Pty(QObject *parent = nullptr) : QObject(parent) {}
    ~Pty() override;
    QString start(const QStringList &command, const QString &dir, int cols, int rows);     // "" – uruchomiony, inaczej błąd
    void write(const QByteArray &data);
    void resize(int cols, int rows);
    bool running() const { return m_pid > 0; }
    QString foreground() const;             // program, który teraz działa na terminalu; "" – sama powłoka
    QString directory() const;              // katalog powłoki
signals:
    void received(const QByteArray &data);
    void finished(int code);                // sygnał: 128 + numer
private:
    bool read(int limit);
    void flush();
    void ended();
    void closeAll();
    int m_fd = -1, m_pidfd = -1;
    pid_t m_pid = 0;
    QByteArray m_out;
    std::unique_ptr<QSocketNotifier> m_in, m_ready, m_end;
};

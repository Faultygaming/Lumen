#pragma once

#include <QObject>
#include <QString>
#include <memory>

#include "screenfeed.h"

// Reads a screen-cast stream the desktop portal opened, shrinking each
// frame to a ScreenGrid on PipeWire's own thread and handing the grids over
// on the GUI thread. libpipewire is loaded when the first stream starts, so
// Lumen runs without it and says so instead.
class PipeWireStream : public QObject {
    Q_OBJECT

public:
    explicit PipeWireStream(QObject *parent = nullptr);
    ~PipeWireStream() override;

    // Takes the remote's file descriptor (it is closed when the stream is)
    // and the node to read. Returns false, with error() set, when PipeWire
    // isn't there or won't connect.
    bool start(int fd, quint32 node);
    void stop();
    QString error() const { return m_error; }

signals:
    void grid(const ScreenGrid &grid);
    void failed(const QString &detail);

private:
    struct Private;
    std::unique_ptr<Private> d;
    QString m_error;
};

#ifndef IMAGESHADEREFFECT_H
#define IMAGESHADEREFFECT_H

#include <QtWidgets>
#include "viewerprofile.h"

struct ImageContent;

// Applies the selected graphics effect to each item in one view.
class ShaderManager : public QObject
{
    Q_OBJECT
public:
    ShaderManager(QObject *parent, const ViewerProfile::Shader &settings);
    /**
     * @brief prepare shader for each page
     * @param ic
     */
    void prepare(QGraphicsPixmapItem* item, const ImageContent& ic, QSize size);
    /**
     * @brief prepareFinished must be called once after all prepare()
     */
    void prepareFinished();
    void prepareInitialize() { m_oldEffect = qvEnums::UnPrepared; }

private:
    void loadShader(QByteArray& target, QString path);

    const ViewerProfile::Shader &m_settings;
    qvEnums::ShaderEffect m_oldEffect = qvEnums::Bilinear;
    QByteArray m_bicubic;
    QByteArray m_lanczos;
};

#endif // IMAGESHADEREFFECT_H

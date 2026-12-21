// InflateModelFace (model_faces.h), with tinf (tinf/, zlib licence).

#include "model_faces.h"
#include "tinf/tinf.h"

namespace t3k_pedal {

bool InflateModelFace(const ModelFace& face, uint8_t* out)
{
    unsigned int len = kFaceW * kFaceH;
    const int    res = tinf_uncompress(out, &len, face.data, face.size);
    return res == TINF_OK && len == (unsigned int)(kFaceW * kFaceH);
}

} // namespace t3k_pedal

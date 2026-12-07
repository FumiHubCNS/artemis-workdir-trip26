#ifndef ART_TSAMIDAREPULSESHAPE_H
#define ART_TSAMIDAREPULSESHAPE_H

#include "TCatPulseShape.h"

namespace art {

class TSamidarePulseShape : public TCatPulseShape {
public:
   TSamidarePulseShape() = default;
   ~TSamidarePulseShape() override = default;

   ULong64_t GetAcquisitionTimestamp() const { return fAcquisitionTimestamp; }
   void SetAcquisitionTimestamp(ULong64_t timestamp) { fAcquisitionTimestamp = timestamp; }
   void Clear(Option_t *opt = "") override;
   void Copy(TObject &obj) const override;

private:
   ULong64_t fAcquisitionTimestamp = 0;

   ClassDefOverride(TSamidarePulseShape, 1)
};

} // namespace art
#endif

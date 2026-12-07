#ifndef ART_TSAMIDAREMAPPINGPROCESSOR_H
#define ART_TSAMIDAREMAPPINGPROCESSOR_H
#include "TProcessor.h"
#include <map>
#include <tuple>
namespace art {
class TSegmentedData;
class TCategorizedData;
class TSamidareMappingProcessor : public TProcessor {
public:
   TSamidareMappingProcessor();
   void Init(TEventCollection *col) override;
   void Process() override;
private:
   TString fInputName, fOutputName, fMapConfig;
   TSegmentedData **fInput = nullptr; //!
   TCategorizedData *fOutput = nullptr; //!
   std::map<std::tuple<int, int, int>, std::pair<int, int>> fChannels; //!
   ClassDefOverride(TSamidareMappingProcessor, 1)
};
}
#endif

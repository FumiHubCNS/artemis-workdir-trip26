/**
 * @file   linkdef_user.h
 * @brief
 *
 * @date   Created:       2013-08-12 14:48:07
 *         Last Modified: 2019-11-07 20:00:41 JST (ota)
 * @author KAWASE Shoichiro <kawase@cns.s.u-tokyo.ac.jp>
 *
 *    Copyright (C) 2013 KAWASE Shoichiro, OTA Shinsuke All rights reserved
 */
#ifndef LINKDEF_USER_H
#define LINKDEF_USER_H


#ifdef __CINT__

#pragma link off all globals;
#pragma link off all classes;
#pragma link off all functions;

#pragma link C++ class art::TCatCribSSDPadConditionProcessor;
#pragma link C++ class art::h445::TCatCribSSDPositionConditionProcessor;
//#pragma link C++ class art::h445::TCatTrackFindWithSiliconProcessor;
#pragma link C++ class art::TCribSSDPulseFinder;
#pragma link C++ class art::TCatCribSSDMappingProcessor;
#pragma link C++ class art::TCatCribSSDPadArray;
#pragma link C++ class art::TCatCribSSDPad;
#pragma link C++ class art::TCatmEnergyCorrectionInMaterial;
#endif // __CINT__

#endif // LINKDEF_USER_H


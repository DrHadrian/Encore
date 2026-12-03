// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
// Stage R1a: prints the real FilterBandDesign responses, to check model.py against the C++.
#include "engine/dsp/FilterBand.h"
#include <cstdio>
#include <cmath>
using namespace encore::dsp;
int main(){ int shape,slope; double f,db,q,fs; 
 while(scanf("%d %d %lf %lf %lf %lf",&shape,&slope,&f,&db,&q,&fs)==6){
  auto d=FilterBandDesign::make({(FilterShape)shape,f,db,q,slope},fs);
  for(double fr: {30.,100.,1000.,5000.,12000.,18000.,20000.}){ std::complex<double> h=1; for(int s=0;s<d.numSections;s++) h*=d.sections[s].responseAt(2*M_PI*fr/fs); printf("%.9f %.9f ",std::abs(h),std::arg(h)); } printf("\n");}}

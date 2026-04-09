#ifndef RTT_ESTIMATOR_PH_H
#define RTT_ESTIMATOR_PH_H

#include "ns3/trace-source-accessor.h"
#include "ns3/traced-value.h"
#include "rtt-estimator.h"

#include <deque>

namespace ns3
{

class RttPeakHopper : public RttEstimator
{
public:
  static TypeId GetTypeId ();

  RttPeakHopper ();
  
  RttPeakHopper (const RttPeakHopper& other);

  // RttEstimator interface
  void Measurement (Time m) override;
  Time ComputeRTO (Time clockGranularity) const override;
  Ptr<RttEstimator> Copy () const override;
  void Reset () override;

  void UpdateFlightInfo (uint32_t flightSize, bool tsEnabled) override;

private:
  //PH-RTO state (paper variables)

  Time     m_rttPrevious;  
  Time     m_rttMax;        
  double   m_booster;       
  double   m_decayFactor;   
  // Time     m_currentRto;    
  TracedValue<Time> m_currentRto;

  uint32_t m_flightSize;    
  bool     m_tsEnabled;

  Time     m_synRtt;
  uint8_t  m_initPhase;     // 0: pre-SYN, 1: post-SYN, 2: steady-state

  uint32_t m_fader;         
  double   m_boosterMax;    
  double   m_initialBooster;
  bool     m_adaptiveMinRto;

  
  // modifications
  bool     m_useWeightedMedian;
  uint32_t m_wmWindowSize;

  std::deque<Time> m_recentRtts;

private:
  Time GetMinRto (Time clockGranularity) const;
  Time ComputeWeightedMedian () const;
};

} // namespace ns3

#endif /* RTT_ESTIMATOR_PH_H */

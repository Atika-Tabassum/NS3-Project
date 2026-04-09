#include "rtt-estimator-ph.h"

#include "ns3/log.h"
#include "ns3/double.h"
#include "ns3/uinteger.h"
#include "ns3/boolean.h"

#include <algorithm>
#include <cmath>


// udp-client class follows the same class definition structure
namespace ns3
{

NS_LOG_COMPONENT_DEFINE ("RttPeakHopper");
NS_OBJECT_ENSURE_REGISTERED (RttPeakHopper);

TypeId
RttPeakHopper::GetTypeId ()
{
  static TypeId tid =
    TypeId ("ns3::RttPeakHopper")
      .SetParent<RttEstimator> ()
      .SetGroupName ("Internet")
      .AddConstructor<RttPeakHopper> ()

      .AddAttribute ("Fader",
                     "Decay speed factor (F)",
                     UintegerValue (16),
                     MakeUintegerAccessor (&RttPeakHopper::m_fader),
                     MakeUintegerChecker<uint32_t> (1))

      .AddAttribute ("BoosterMax",
                     "Maximum booster value (B_max)",
                     DoubleValue (0.5),
                     MakeDoubleAccessor (&RttPeakHopper::m_boosterMax),
                     MakeDoubleChecker<double> (0.0))

      .AddAttribute ("InitialBooster",
                     "Initial booster for first data RTT (B_INIT)",
                     DoubleValue (0.25),
                     MakeDoubleAccessor (&RttPeakHopper::m_initialBooster),
                     MakeDoubleChecker<double> (0.0))

      .AddAttribute ("AdaptiveMinRto",
                     "Use RTTmax + 2G as minimum RTO",
                     BooleanValue (true),
                     MakeBooleanAccessor (&RttPeakHopper::m_adaptiveMinRto),
                     MakeBooleanChecker ())

      .AddAttribute ("UseWeightedMedian",
                     "Enable weighted-median short-term estimator",
                     BooleanValue (false),
                     MakeBooleanAccessor (&RttPeakHopper::m_useWeightedMedian),
                     MakeBooleanChecker ())

      .AddAttribute ("WmWindowSize",
                     "Window size for weighted median",
                     UintegerValue (8),
                     MakeUintegerAccessor (&RttPeakHopper::m_wmWindowSize),
                     MakeUintegerChecker<uint32_t> (1))
        
      .AddTraceSource ("CurrentRto",
                       "The current RTO value computed by the PH-RTO algorithm",
                       MakeTraceSourceAccessor (&RttPeakHopper::m_currentRto),
                       "ns3::Time::TracedValueCallback");               
  return tid;
}

RttPeakHopper::RttPeakHopper ()
{
  Reset ();
}

RttPeakHopper::RttPeakHopper (const RttPeakHopper& other)
  : RttEstimator (other),
    m_rttPrevious (other.m_rttPrevious),
    m_rttMax (other.m_rttMax),
    m_booster (other.m_booster),
    m_decayFactor (other.m_decayFactor),
    m_currentRto (other.m_currentRto),
    m_flightSize (other.m_flightSize),
    m_tsEnabled (other.m_tsEnabled),
    m_synRtt (other.m_synRtt),
    m_initPhase (other.m_initPhase),
    m_fader (other.m_fader),
    m_boosterMax (other.m_boosterMax),
    m_initialBooster (other.m_initialBooster),
    m_adaptiveMinRto (other.m_adaptiveMinRto),
    m_useWeightedMedian (other.m_useWeightedMedian),
    m_wmWindowSize (other.m_wmWindowSize),
    m_recentRtts (other.m_recentRtts)
{
}

void
RttPeakHopper::Reset ()
{
  NS_LOG_FUNCTION (this);

  RttEstimator::Reset ();

  m_rttPrevious = Time (0);
  m_rttMax = Time (0);
  m_booster = 0.0;
  m_decayFactor = 1.0;
  m_currentRto = Seconds (3); // initial RTO 3 seconds(according to PH RTO) 

  m_flightSize = 1;
  m_tsEnabled = false;

  m_synRtt = Time (0);
  m_initPhase = 0;

  m_recentRtts.clear ();
}

void
RttPeakHopper::UpdateFlightInfo (uint32_t flightSize, bool tsEnabled)
{
  NS_LOG_FUNCTION (this << flightSize << tsEnabled);
  m_flightSize = std::max (1u, flightSize);
  m_tsEnabled = tsEnabled;
}

Time
RttPeakHopper::ComputeWeightedMedian () const
{
  // std::cout << "Computing weighted median from recent RTTs: ";
  uint32_t K = m_recentRtts.size ();
  if (K == 0)
    {
      return Time (0);
    }

  std::vector<std::pair<Time, double>> weighted;
  weighted.reserve (K); 
  double totalWeight = 0.0;
  for (uint32_t i = 0; i < K; ++i)
    {
      double w = std::pow (2.0, static_cast<double> (i)); // oldest=1, newest=2^(K-1)
      weighted.emplace_back (m_recentRtts[i], w);
      totalWeight += w;
    }

  std::sort (weighted.begin (), weighted.end (),
             [](const std::pair<Time, double>& a, const std::pair<Time, double>& b) {
               return a.first < b.first;
             });

  double cumWeight = 0.0;
  double halfWeight = totalWeight / 2.0;
  for (const auto& p : weighted)
    {
      cumWeight += p.second;
      if (cumWeight >= halfWeight)
        {
          // std::cout << "Selected weighted median RTT: " << p.first.GetSeconds () << "s with cumulative weight " << cumWeight << std::endl;
          return p.first;
        }
    }

  // std::cout << "Warning: cumulative weight did not reach half total; returning largest RTT: " << weighted.back ().first.GetSeconds () << "s" << std::endl;  

  return weighted.back ().first; 
}

Time
RttPeakHopper::GetMinRto (Time G) const
{
  if (!m_adaptiveMinRto)
    {
      NS_LOG_DEBUG("Using fixed min RTO of 1s");
      return Seconds (1);
    }
  return m_rttMax + 2 * G;
}

void
RttPeakHopper::Measurement (Time m)
{
  NS_LOG_FUNCTION (this << m);

  if (m_useWeightedMedian)
    {
      m_recentRtts.push_back (m);
      if (m_recentRtts.size () > m_wmWindowSize)
        {
          m_recentRtts.pop_front ();
        }
    }

  // Initialization phases
  if (m_initPhase == 0)
    {
      // SYN-ACK RTT
      m_synRtt = m;
      m_currentRto = 3 * m;
      m_rttPrevious = m;
      m_initPhase = 1;
      return;
    }

  if (m_initPhase == 1)
    {
      // First data RTT
      Time RTT_segment = m;
      NS_LOG_DEBUG("First data RTT: " << RTT_segment.GetSeconds () << "s");
      m_currentRto = (1.0 + m_initialBooster) * RTT_segment;
      m_rttPrevious = m;
      m_initPhase = 2;
      return;
    }

  // Steady state 

  // Step 1: delta (normalized change from previous RTT sample)
  double delta =
    (m.GetSeconds () - m_rttPrevious.GetSeconds ()) /
    std::max (m_rttPrevious.GetSeconds (), 1e-9);
  
  NS_LOG_DEBUG("Previous RTT: " << m_rttPrevious.GetSeconds () << "s, "
            << "Current RTT: " << m.GetSeconds () << "s, ");
  NS_LOG_DEBUG("delta: " << delta);  

  // Auto-tune F and B_max based on timestamps (paper Section III.B)
  uint32_t effectiveS = m_tsEnabled ? static_cast<uint32_t> (m_flightSize) 
                                    : 1;
  double effectiveBmax = m_tsEnabled ? m_boosterMax
                                     : 1.0;

  // Step 2: decay factor  D = 1 - 1/(F*S)
  m_decayFactor = 1.0 - 1.0 / (static_cast<double> (m_fader) * effectiveS);
   NS_LOG_DEBUG("Effective flight size S: " << effectiveS << ", "
            << "Decay factor D: " << m_decayFactor);

  // Step 3: booster update  B = min(max(2*delta, D*B), B_max)
  m_booster = std::min (
    std::max (2.0 * delta, m_decayFactor * m_booster),
    effectiveBmax);
  
   NS_LOG_DEBUG("Booster B: " << m_booster);  

  // Step 4: RTT_max = max(sample, previous)
  m_rttMax = std::max (m, m_rttPrevious);
  if (m_useWeightedMedian)
    {
      // m_rttMax = std::max (m_rttMax, ComputeWeightedMedian ());
      m_rttMax = ComputeWeightedMedian ();
    }
    else
    {
       NS_LOG_DEBUG("not using weighted median, RTT_max = " << m_rttMax.GetSeconds () << "s");
    }

  // Step 5: RTO = max(D*RTO, (1+B)*RTT_max)
  Time decayRto = Seconds(m_decayFactor * m_currentRto.Get().GetSeconds());
  Time boostedRto = Seconds((1.0 + m_booster) * m_rttMax.GetSeconds());

  Time candidate = std::max(decayRto, boostedRto);

  m_currentRto = std::max(candidate, GetMinRto(Seconds(0)));
  m_estimatedRtt = m;
  m_estimatedVariation = Abs (m - m_rttPrevious);

  m_rttPrevious = m;
  m_nSamples++;
}


Time
RttPeakHopper::ComputeRTO (Time clockGranularity) const
{
  // Apply min-RTO floor using the real clock granularity
  // return std::max(m_currentRto.Get().GetSeconds(), GetMinRto(clockGranularity));
  Time minRto = GetMinRto(clockGranularity);
  Time candidateRTO = Seconds(m_currentRto.Get().GetSeconds());
  return std::max(candidateRTO, minRto);
}

Ptr<RttEstimator>
RttPeakHopper::Copy () const
{
  return CopyObject<RttPeakHopper> (this);
}
} // namespace ns3

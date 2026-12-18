/*
 * log.h: SAT>IP plugin for the Video Disk Recorder
 *
 * See the README file for copyright information and how to reach the author.
 *
 */

#pragma once

#include "config.h"

#define _E_(x...) do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgToStdout)) { printf(x); printf("\n"); } else if (SatipConfig.IsDebugMode(cSatipConfig::DbgToStderr)) { fprintf(stderr,x); fprintf(stderr,"\n"); } else esyslog(x); } while (0)
#define _I_(x...) do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgToStdout)) { printf(x); printf("\n"); } else if (SatipConfig.IsDebugMode(cSatipConfig::DbgToStderr)) { fprintf(stderr,x); fprintf(stderr,"\n"); } else isyslog(x); } while (0)
#define _D_(x...) do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgToStdout)) { printf(x); printf("\n"); } else if (SatipConfig.IsDebugMode(cSatipConfig::DbgToStderr)) { fprintf(stderr,x); fprintf(stderr,"\n"); } else dsyslog(x); } while (0)

#define error(x...)   _E_("SATIP-ERROR: " x)
#define info(x...)    _I_("SATIP: " x)

#define dbg_funcname(x...)       do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgCallStack))        _D_("SATIP: calling " x); } while (0)
#define dbg_curlinfo(x...)       do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgCurlDataFlow))     _D_("SATIP: CURLINFO: " x); } while (0)
#define dbg_parsing(x...)        do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgDataParsing))      _D_("SATIP: parsing: " x); } while (0)
#define dbg_tunerstate(x...)     do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgTunerState))       _D_("SATIP: tunerstate " x); } while (0)
#define dbg_rtsp(x...)           do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgRtspResponse))     _D_("SATIP: RTSP " x); } while (0)
#define dbg_rtp_perf(x...)       do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgRtpPerformance))   _D_("SATIP: RTP performance " x); } while (0)
#define dbg_rtp_packet(x...)     do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgRtpPacket))        _D_("SATIP: RTP " x); } while (0)
#define dbg_sectionfilter(x...)  do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgSectionFiltering)) _D_("SATIP: sectionfilter " x); } while (0)
#define dbg_chan_switch(x...)    do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgChannelSwitching)) _D_("SATIP: channel " x); } while (0)
#define dbg_pwr_save(x...)       do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgPowerSave))        _D_("SATIP: power save " x); } while (0)
#define dbg_rtcp(x...)           do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgRtcp))             _D_("SATIP: RTCP " x); } while (0)
#define dbg_ci(x...)             do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgCommonInterface))  _D_("SATIP: CI " x); } while (0)
#define dbg_pids(x...)           do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgPids))             _D_("SATIP: PIDS " x); } while (0)
#define dbg_msearch(x...)        do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgDiscovery))        _D_("SATIP: MSEARCH " x); } while (0)
#define dbg_reserved1(x...)      do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgReserved1))        _D_("SATIP: dbg_reserved1 " x); } while (0)
#define dbg_funcname_ext(x...)   do { if (SatipConfig.IsDebugMode(cSatipConfig::DbgCallStackExt))     _D_("SATIP16: calling " x); } while (0)

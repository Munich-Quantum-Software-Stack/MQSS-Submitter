/*
 * Copyright (c) 2026 MQSS Maintainers
 * All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

// Compiled once per supported Spec Version (see tests/CMakeLists.txt), each
// time against that version's own vendored `qdmi/client.h`/`qdmi/constants.h`.
// Sibling to BootstrapSubsetSignatureCheck.cpp, but for a different risk
// class: every QDMI enumerator this library's shared, non-version-templated
// code (Job.cpp, Device.cpp, Operation.cpp, Site.cpp, DriverImpl.cpp,
// DeviceProperties.{h,cpp}, Bootstrap.cpp, PayloadFormat.cpp) hand-mirrors
// as a bare `constexpr int`, assumed stable across every supported Spec
// Version. A real header change to any of these values fails the build
// here, not a live call.
//
// Deliberately excluded (verified elsewhere instead, see
// docs/adding-a-qdmi-version.md):
//   - Version-gated enumerators, already static_assert'd in their
//     own src/internal/adapters/AdapterDescriptor_X_Y_Z.cpp (e.g.
//     QDMI_PROGRAM_FORMAT_BATCHJOB, QDMI_DEVICE_PROPERTY_CHILDDEVICES/
//     QUEUELENGTH, QDMI_JOB_PROPERTY_QUEUEPOSITION).
//   - The frozen bootstrap subset's 5 function *signatures*, covered by
//     BootstrapSubsetSignatureCheck.cpp.
//   - DriverImpl.h's RawDeviceQueryPropertyFn/RawOperationQueryPropertyFn
//     function-*signature* mirrors -- a different risk class, not enum
//     values.

#include <qdmi/client.h>
#include <qdmi/constants.h>

namespace {

// Mirrors src/Job.cpp's JobParameter*/JobProperty*/JobResult* and
// QdmiJobStatusCreated.
static_assert(QDMI_JOB_PARAMETER_PROGRAMFORMAT == 0);
static_assert(QDMI_JOB_PARAMETER_PROGRAM == 1);
static_assert(QDMI_JOB_PARAMETER_SHOTSNUM == 2);
static_assert(QDMI_JOB_PROPERTY_ID == 0);
static_assert(QDMI_JOB_PROPERTY_PROGRAMFORMAT == 1);
static_assert(QDMI_JOB_PROPERTY_PROGRAM == 2);
static_assert(QDMI_JOB_PROPERTY_SHOTSNUM == 3);
// Job.cpp casts QDMI_JOB_STATUS_T straight to `JobStatus`, relying on both
// being declared in exactly the same order (Created=0..Failed=6); only
// CREATED's and FAILED's values are used (as the accepted range), but the
// whole ordering is verified here since the cast depends on it.
static_assert(QDMI_JOB_STATUS_CREATED == 0);
static_assert(QDMI_JOB_STATUS_SUBMITTED == 1);
static_assert(QDMI_JOB_STATUS_QUEUED == 2);
static_assert(QDMI_JOB_STATUS_RUNNING == 3);
static_assert(QDMI_JOB_STATUS_DONE == 4);
static_assert(QDMI_JOB_STATUS_CANCELED == 5);
static_assert(QDMI_JOB_STATUS_FAILED == 6);
static_assert(QDMI_JOB_RESULT_SHOTS == 0);
static_assert(QDMI_JOB_RESULT_HIST_KEYS == 1);
static_assert(QDMI_JOB_RESULT_HIST_VALUES == 2);

// Mirrors src/Operation.cpp's OperationProperty{Name..MeanShuttlingSpeed}.
static_assert(QDMI_OPERATION_PROPERTY_NAME == 0);
static_assert(QDMI_OPERATION_PROPERTY_QUBITSNUM == 1);
static_assert(QDMI_OPERATION_PROPERTY_PARAMETERSNUM == 2);
static_assert(QDMI_OPERATION_PROPERTY_DURATION == 3);
static_assert(QDMI_OPERATION_PROPERTY_FIDELITY == 4);
static_assert(QDMI_OPERATION_PROPERTY_INTERACTIONRADIUS == 5);
static_assert(QDMI_OPERATION_PROPERTY_BLOCKINGRADIUS == 6);
static_assert(QDMI_OPERATION_PROPERTY_IDLINGFIDELITY == 7);
static_assert(QDMI_OPERATION_PROPERTY_ISZONED == 8);
static_assert(QDMI_OPERATION_PROPERTY_SITES == 9);
static_assert(QDMI_OPERATION_PROPERTY_MEANSHUTTLINGSPEED == 10);

// Mirrors src/Site.cpp's SiteProperty{Index..SubmoduleIndex}.
static_assert(QDMI_SITE_PROPERTY_INDEX == 0);
static_assert(QDMI_SITE_PROPERTY_T1 == 1);
static_assert(QDMI_SITE_PROPERTY_T2 == 2);
static_assert(QDMI_SITE_PROPERTY_NAME == 3);
static_assert(QDMI_SITE_PROPERTY_XCOORDINATE == 4);
static_assert(QDMI_SITE_PROPERTY_YCOORDINATE == 5);
static_assert(QDMI_SITE_PROPERTY_ZCOORDINATE == 6);
static_assert(QDMI_SITE_PROPERTY_ISZONE == 7);
static_assert(QDMI_SITE_PROPERTY_XEXTENT == 8);
static_assert(QDMI_SITE_PROPERTY_YEXTENT == 9);
static_assert(QDMI_SITE_PROPERTY_ZEXTENT == 10);
static_assert(QDMI_SITE_PROPERTY_MODULEINDEX == 11);
static_assert(QDMI_SITE_PROPERTY_SUBMODULEINDEX == 12);

// Mirrors src/Device.cpp's DeviceProperty{Version..PulseSupport,
// MinAtomDistance,SupportedProgramFormats} and its local OperationPropertyName
// copy (same enumerator as the block above).
static_assert(QDMI_DEVICE_PROPERTY_VERSION == 1);
static_assert(QDMI_DEVICE_PROPERTY_STATUS == 2);
static_assert(QDMI_DEVICE_PROPERTY_LIBRARYVERSION == 3);
static_assert(QDMI_DEVICE_PROPERTY_QUBITSNUM == 4);
static_assert(QDMI_DEVICE_PROPERTY_SITES == 5);
static_assert(QDMI_DEVICE_PROPERTY_OPERATIONS == 6);
static_assert(QDMI_DEVICE_PROPERTY_COUPLINGMAP == 7);
static_assert(QDMI_DEVICE_PROPERTY_NEEDSCALIBRATION == 8);
static_assert(QDMI_DEVICE_PROPERTY_PULSESUPPORT == 9);
static_assert(QDMI_DEVICE_PROPERTY_MINATOMDISTANCE == 14);
static_assert(QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS == 15);

// Mirrors src/Device.cpp's QdmiDeviceStatus{Offline,Calibration} and
// QdmiPulseSupportLevel{None,SiteAndChannel}. status() adds one to cast onto
// `BackendStatus`, pulseSupportLevel() casts straight to `PulseSupportLevel`;
// only the endpoints are used (as the accepted range), but the whole ordering
// is verified here since both casts depend on it. QDMI_DEVICE_STATUS_MAX
// pins CALIBRATION as the last status, so a new one fails here first.
static_assert(QDMI_DEVICE_STATUS_OFFLINE == 0);
static_assert(QDMI_DEVICE_STATUS_IDLE == 1);
static_assert(QDMI_DEVICE_STATUS_BUSY == 2);
static_assert(QDMI_DEVICE_STATUS_ERROR == 3);
static_assert(QDMI_DEVICE_STATUS_MAINTENANCE == 4);
static_assert(QDMI_DEVICE_STATUS_CALIBRATION == 5);
static_assert(QDMI_DEVICE_STATUS_MAX == 6);
static_assert(QDMI_DEVICE_PULSE_SUPPORT_LEVEL_NONE == 0);
static_assert(QDMI_DEVICE_PULSE_SUPPORT_LEVEL_SITE == 1);
static_assert(QDMI_DEVICE_PULSE_SUPPORT_LEVEL_CHANNEL == 2);
static_assert(QDMI_DEVICE_PULSE_SUPPORT_LEVEL_SITEANDCHANNEL == 3);

// Mirrors src/internal/DriverImpl.cpp's SessionPropertyDevices/
// DevicePropertyName.
static_assert(QDMI_SESSION_PROPERTY_DEVICES == 0);
static_assert(QDMI_DEVICE_PROPERTY_NAME == 0);

// Mirrors src/internal/DeviceProperties.h's
// kDeviceProperty{LengthUnit..DurationScaleFactor}.
static_assert(QDMI_DEVICE_PROPERTY_LENGTHUNIT == 10);
static_assert(QDMI_DEVICE_PROPERTY_LENGTHSCALEFACTOR == 11);
static_assert(QDMI_DEVICE_PROPERTY_DURATIONUNIT == 12);
static_assert(QDMI_DEVICE_PROPERTY_DURATIONSCALEFACTOR == 13);

// Mirrors src/internal/DeviceProperties.cpp's QdmiError{Fatal..Timeout}.
static_assert(QDMI_ERROR_FATAL == -1);
static_assert(QDMI_ERROR_OUTOFMEM == -2);
static_assert(QDMI_ERROR_NOTIMPLEMENTED == -3);
static_assert(QDMI_ERROR_LIBNOTFOUND == -4);
static_assert(QDMI_ERROR_NOTFOUND == -5);
static_assert(QDMI_ERROR_OUTOFRANGE == -6);
static_assert(QDMI_ERROR_INVALIDARGUMENT == -7);
static_assert(QDMI_ERROR_PERMISSIONDENIED == -8);
static_assert(QDMI_ERROR_NOTSUPPORTED == -9);
static_assert(QDMI_ERROR_BADSTATE == -10);
static_assert(QDMI_ERROR_TIMEOUT == -11);

// Mirrors src/internal/Bootstrap.cpp's QdmiSuccess, QdmiErrorNotSupported,
// SessionPropertyDevices, DevicePropertyLibraryVersion (same enumerators as
// the blocks above) and SessionParameter{Token..ProjectId}.
static_assert(QDMI_SUCCESS == 0);
static_assert(QDMI_SESSION_PARAMETER_TOKEN == 0);
static_assert(QDMI_SESSION_PARAMETER_AUTHFILE == 1);
static_assert(QDMI_SESSION_PARAMETER_AUTHURL == 2);
static_assert(QDMI_SESSION_PARAMETER_USERNAME == 3);
static_assert(QDMI_SESSION_PARAMETER_PASSWORD == 4);
static_assert(QDMI_SESSION_PARAMETER_PROJECTID == 5);

// Mirrors src/internal/PayloadFormat.cpp's case 0..8 (both directions).
static_assert(QDMI_PROGRAM_FORMAT_QASM2 == 0);
static_assert(QDMI_PROGRAM_FORMAT_QASM3 == 1);
static_assert(QDMI_PROGRAM_FORMAT_QIRBASESTRING == 2);
static_assert(QDMI_PROGRAM_FORMAT_QIRBASEMODULE == 3);
static_assert(QDMI_PROGRAM_FORMAT_QIRADAPTIVESTRING == 4);
static_assert(QDMI_PROGRAM_FORMAT_QIRADAPTIVEMODULE == 5);
static_assert(QDMI_PROGRAM_FORMAT_CALIBRATION == 6);
static_assert(QDMI_PROGRAM_FORMAT_QPY == 7);
static_assert(QDMI_PROGRAM_FORMAT_IQMJSON == 8);

// Shared internal::kCustomPropertySlot1, reused by every QDMI enum family
// with a CUSTOM1..5 slot -- verified against each family's own name, since
// the values agreeing today doesn't guarantee they stay in lockstep.
static_assert(QDMI_DEVICE_PROPERTY_CUSTOM1 == 999999995);
static_assert(QDMI_SITE_PROPERTY_CUSTOM1 == 999999995);
static_assert(QDMI_OPERATION_PROPERTY_CUSTOM1 == 999999995);
static_assert(QDMI_PROGRAM_FORMAT_CUSTOM1 == 999999995);
static_assert(QDMI_JOB_RESULT_CUSTOM1 == 999999995);
static_assert(QDMI_JOB_PARAMETER_CUSTOM1 == 999999995);
static_assert(QDMI_JOB_PROPERTY_CUSTOM1 == 999999995);
static_assert(QDMI_SESSION_PARAMETER_CUSTOM1 == 999999995);

} // namespace

# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

include(FetchContent)

set(MQSS_INTEGRATION_FRAMEWORK_COMMIT develop)

set(MQSS_ENABLE_RABBITMQ_TRANSPORT
    OFF
    CACHE
      BOOL
      "Disable RabbitMQ transport - this library only needs mqss::CircuitFormat"
      FORCE)
option(BUILD_TESTING "" OFF)

FetchContent_Declare(
  mqss_integration_framework
  GIT_REPOSITORY
    https://github.com/Munich-Quantum-Software-Stack/MQSS-Integration-Deployment-Framework.git
  GIT_TAG ${MQSS_INTEGRATION_FRAMEWORK_COMMIT})

FetchContent_MakeAvailable(mqss_integration_framework)

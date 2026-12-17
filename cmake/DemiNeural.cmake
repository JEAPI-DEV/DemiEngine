include_guard(GLOBAL)
include(FetchContent)

# A developer may supply a compatible SDK with other execution providers
# (for example MIGraphX or OpenVINO). Gameplay never depends on provider types.
set(DEMI_ONNXRUNTIME_ROOT "" CACHE PATH "ONNX Runtime 1.23.2+ SDK root")
set(DEMI_NEURAL_GPU_LIBRARY_DIRS "" CACHE STRING
    "Redistributable GPU distribution roots containing lib/ and LICENSE")
if(DEMI_ONNXRUNTIME_ROOT)
  set(demi_ort_root "${DEMI_ONNXRUNTIME_ROOT}")
elseif(ANDROID)
  FetchContent_Declare(demi_onnxruntime
    URL https://repo.maven.apache.org/maven2/com/microsoft/onnxruntime/onnxruntime-android/1.23.2/onnxruntime-android-1.23.2.aar
    URL_HASH SHA256=82048d1f462218adae4ba76477089ab0ba76093d84f733540066db1a8ba6b827
    DOWNLOAD_NAME onnxruntime-android.zip)
  FetchContent_Populate(demi_onnxruntime)
  set(demi_ort_root "${demi_onnxruntime_SOURCE_DIR}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  # The base library includes CPU execution; GPU providers load on demand.
  FetchContent_Declare(demi_onnxruntime
    URL https://github.com/microsoft/onnxruntime/releases/download/v1.23.2/onnxruntime-linux-x64-gpu-1.23.2.tgz
    URL_HASH SHA256=2083e361072a79ce16a90dcd5f5cb3ab92574a82a3ce0ac01e5cfa3158176f53)
  FetchContent_Populate(demi_onnxruntime)
  set(demi_ort_root "${demi_onnxruntime_SOURCE_DIR}")
else()
  message(FATAL_ERROR "Provide DEMI_ONNXRUNTIME_ROOT for this platform's ONNX Runtime SDK")
endif()

if(ANDROID)
  set(demi_ort_include "${demi_ort_root}/headers")
  set(demi_ort_library "${demi_ort_root}/jni/${ANDROID_ABI}/libonnxruntime.so")
  set(DEMI_NEURAL_RUNTIME_DIRECTORY "${demi_ort_root}/jni/${ANDROID_ABI}")
else()
  set(demi_ort_include "${demi_ort_root}/include")
  find_library(demi_ort_library NAMES onnxruntime
    PATHS "${demi_ort_root}/lib" NO_DEFAULT_PATH REQUIRED)
  set(DEMI_NEURAL_RUNTIME_DIRECTORY "${demi_ort_root}/lib")
endif()
if(NOT EXISTS "${demi_ort_include}/onnxruntime_cxx_api.h" OR NOT EXISTS "${demi_ort_library}")
  message(FATAL_ERROR "The ONNX Runtime SDK must contain C++ headers and its native library")
endif()
add_library(demi-onnxruntime SHARED IMPORTED GLOBAL)
set_target_properties(demi-onnxruntime PROPERTIES
  IMPORTED_LOCATION "${demi_ort_library}"
  INTERFACE_INCLUDE_DIRECTORIES "${demi_ort_include}")

add_library(demi-neural-model STATIC
  src/demi/runtime/neural/Tensor.cpp
  src/demi/runtime/neural/TensorTransfer.cpp
  src/demi/runtime/neural/Model.cpp)
target_include_directories(demi-neural-model PUBLIC src)
target_compile_features(demi-neural-model PUBLIC cxx_std_20)
target_link_libraries(demi-neural-model PRIVATE demi-onnxruntime ${CMAKE_DL_LIBS})
# Some legacy providers lack ORT's provider-neutral transfer implementation.
# This private CUDA transfer adapter uses SDK declarations only; the runtime
# library is loaded dynamically and is never a mandatory player dependency.
set(DEMI_CUDA_RUNTIME_INCLUDE "" CACHE PATH "Optional CUDA runtime headers for resident CUDA tensors")
if(DEMI_CUDA_RUNTIME_INCLUDE)
  target_include_directories(demi-neural-model PRIVATE "${DEMI_CUDA_RUNTIME_INCLUDE}")
  target_compile_definitions(demi-neural-model PRIVATE DEMI_NEURAL_CUDA_TRANSFER=1)
endif()

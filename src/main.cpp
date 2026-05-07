#include <iostream>
#include "logger.h"
#include <opencv2/opencv.hpp>
#include <npp.h>
#include <nppi.h>
#include <cuda_runtime.h>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
#include <libavutil/pixdesc.h>
#include <SDL2/SDL.h>
}

// 獲取目前環境支援的所有硬體類型
std::vector<AVHWDeviceType> get_supported_hw_types()
{
    auto logger = customLogger::getInstance();
    std::vector<AVHWDeviceType> types;
    AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;

    while ((type = av_hwdevice_iterate_types(type)) != AV_HWDEVICE_TYPE_NONE)
    {
        types.push_back(type);
        // 印出硬體名稱，如 "cuda", "qsv", "videotoolbox"
        logger->info("Detected HW support: {}", av_hwdevice_get_type_name(type));
    }
    return types;
}

const AVCodec *find_hw_decoder(AVCodecID id, AVHWDeviceType type)
{
    const AVCodec *codec = nullptr;
    void *i = nullptr;

    while ((codec = av_codec_iterate(&i)))
    {
        if (codec->id != id || !av_codec_is_decoder(codec))
        {
            continue;
        }

        // 遍歷該編解碼器的硬體配置
        for (int j = 0;; j++)
        {
            const AVCodecHWConfig *config = avcodec_get_hw_config(codec, j);
            if (!config)
                break;

            // 判斷是否支援 HW_DEVICE_CTX 且硬體類型相符
            if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
                config->device_type == type)
            {
                return codec;
            }
        }
    }
    return nullptr;
}

static enum AVPixelFormat get_hw_format(AVCodecContext *ctx, const enum AVPixelFormat *pix_fmts)
{
    for (const enum AVPixelFormat *p = pix_fmts; *p != -1; p++)
    {
        if (*p == AV_PIX_FMT_CUDA)
        {
            // 可以在這裡加一個 log 確認解析度
            printf("Attempting CUDA init: %dx%d\n", ctx->width, ctx->height);
            return *p;
        }
    }
    return AV_PIX_FMT_NONE;
}

int main()
{
    auto customLogger = customLogger::getInstance();
    customLogger->info("FFMPEG version:{}", av_version_info());
    int ret = 0;
    // std::vector<AVHWDeviceType> hw_types = get_supported_hw_types();

    const char *rtsp_url = "rtsp://192.168.33.76:8554/test";
    avformat_network_init();
    AVFormatContext *pFormatCtx = avformat_alloc_context();
    AVDictionary *options = NULL;
    // 強制使用 TCP 傳輸 (有效解決遺失封包問題)
    av_dict_set(&options, "rtsp_transport", "tcp", 0);
    // 設置超時時間 (微秒)，例如 5 秒
    av_dict_set(&options, "stimeout", "5000000", 0);
    // 增加緩衝區大小 (4K 影像建議加大)
    av_dict_set(&options, "buffer_size", "10485760", 0);
    if (avformat_open_input(&pFormatCtx, rtsp_url, NULL, NULL) != 0)
    {
        customLogger->debug("open input failed!");
        return -1;
    }
    if (avformat_find_stream_info(pFormatCtx, NULL) < 0)
    {
        customLogger->debug("stream not found!");
        return -1;
    }
    int videoStream = -1;
    for (unsigned int i = 0; i < pFormatCtx->nb_streams; i++)
    {
        if (pFormatCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO)
        {
            videoStream = i;
            break;
        }
    }
    if (videoStream == -1)
        return -1;

    customLogger->debug("get stream infomation.");
    AVCodecParameters *pCodecPar = pFormatCtx->streams[videoStream]->codecpar;

    AVHWDeviceType hwType = AV_HWDEVICE_TYPE_CUDA;
    customLogger->debug("find stream codec id.");

    const AVCodec *pCodec = avcodec_find_decoder(pCodecPar->codec_id);
    AVCodecContext *pCodecCtx = avcodec_alloc_context3(pCodec);
    // 在 avcodec_alloc_context3 之後
    if (pCodecPar->extradata_size > 0)
    {
        pCodecCtx->extradata = (uint8_t *)av_mallocz(pCodecPar->extradata_size + AV_INPUT_BUFFER_PADDING_SIZE);
        memcpy(pCodecCtx->extradata, pCodecPar->extradata, pCodecPar->extradata_size);
        pCodecCtx->extradata_size = pCodecPar->extradata_size;
    }
    avcodec_parameters_to_context(pCodecCtx, pCodecPar);
    // 強制設定執行緒數量為 1，這對硬體初始化最穩定
    pCodecCtx->thread_count = 1;

    customLogger->debug("init hardware codec context.");
    // C. 初始化硬體設備上下文
    AVBufferRef *hw_device_ctx = NULL;
    if (av_hwdevice_ctx_create(&hw_device_ctx, hwType, NULL, NULL, 0) >= 0)
    {
        pCodecCtx->hw_device_ctx = av_buffer_ref(hw_device_ctx);
        pCodecCtx->opaque = (void *)(intptr_t)AV_PIX_FMT_CUDA;
        pCodecCtx->get_format = get_hw_format;
    }
    else
    {
        customLogger->error("Failed to create HW device context.");
    }
    customLogger->debug("open stream.");
    ret = avcodec_open2(pCodecCtx, pCodec, NULL);
    // 在 avcodec_open2 失敗或初始化失敗時
    if (ret < 0)
    {
        customLogger->warn("Hardware acceleration failed, switching to software decoder...");
        // 釋放原本的 Context 並重新用軟體解碼器初始化
        pCodec = avcodec_find_decoder(pCodecPar->codec_id);
        // ... 重新配置 pCodecCtx ...
    }
    AVPacket *packet = av_packet_alloc();
    AVFrame *pFrame = av_frame_alloc();
    // 宣告用於硬體轉軟體的 Frame
    AVFrame *sw_frame = av_frame_alloc();
    AVFrame *display_frame = av_frame_alloc();

    // init nvidia npp context
    NppStreamContext nppCtx;
    cudaStream_t cudaStream;
    cudaStreamCreate(&cudaStream);
    nppCtx.hStream = cudaStream;

    // 在迴圈外初始化 SwsContext 與 cv::Mat
    struct SwsContext *sws_ctx = sws_getContext(
        pCodecCtx->width,
        pCodecCtx->height,
        pCodecCtx->pix_fmt,
        pCodecCtx->width,
        pCodecCtx->height,
        AV_PIX_FMT_BGR24, // 目標格式
        SWS_BICUBIC,
        NULL, NULL, NULL);

    int deviceId = 0;
    cudaGetDevice(&deviceId);
    cudaDeviceProp deviceProp;
    cudaGetDeviceProperties(&deviceProp, deviceId);
    nppCtx.nCudaDeviceId = deviceId;
    int stepBytes;
    uint8_t *pDeviceRGB = nppiMalloc_8u_C3(pCodecCtx->width, pCodecCtx->height, &stepBytes);

    // 預先配置 Mat，避免迴圈內重複 alloc
    cv::Mat bgrMat(pCodecCtx->height, pCodecCtx->width, CV_8UC3);
    cv::namedWindow("FFmpeg Decoded Frame show on opencv", cv::WINDOW_NORMAL);
    bool keepRunning = true;
    while (keepRunning)
    {
        while (av_read_frame(pFormatCtx, packet) >= 0)
        {
            if (packet->stream_index == videoStream)
            {
                if (avcodec_send_packet(pCodecCtx, packet) == 0)
                {
                    while (avcodec_receive_frame(pCodecCtx, pFrame) == 0)
                    {
                        display_frame = pFrame;

                        // 1. 檢查是否為硬體格式 (CUDA)
                        if (pFrame->format == AV_PIX_FMT_CUDA)
                        {
                            Npp8u *pSrc[2] = {(Npp8u *)pFrame->data[0], (Npp8u *)pFrame->data[1]};
                            NppiSize oSize = {pFrame->width, pFrame->height};
                            nppiNV12ToBGR_8u_P2C3R_Ctx(pSrc, pFrame->linesize[0], pDeviceRGB, stepBytes, oSize, nppCtx);
                            cudaMemcpy2DAsync(bgrMat.data, bgrMat.step,
                                              pDeviceRGB, stepBytes,
                                              pCodecCtx->width * 3, pCodecCtx->height,
                                              cudaMemcpyDeviceToHost, cudaStream);
                            cudaStreamSynchronize(cudaStream);
                        }
                        else
                        {
                            sws_ctx = sws_getCachedContext(sws_ctx,
                                                           display_frame->width, display_frame->height, (AVPixelFormat)display_frame->format,
                                                           display_frame->width, display_frame->height, AV_PIX_FMT_BGR24,
                                                           SWS_BICUBIC, NULL, NULL, NULL);

                            // 3. 確保 cv::Mat 大小正確
                            if (bgrMat.empty() || bgrMat.cols != display_frame->width || bgrMat.rows != display_frame->height)
                            {
                                bgrMat.create(display_frame->height, display_frame->width, CV_8UC3);
                            }

                            // 4. 轉換格式
                            uint8_t *destData[4] = {bgrMat.data, nullptr, nullptr, nullptr};
                            int destLinesize[4] = {static_cast<int>(bgrMat.step), 0, 0, 0};

                            sws_scale(sws_ctx,
                                      display_frame->data, display_frame->linesize, 0,
                                      display_frame->height, destData, destLinesize);
                        }
                        // 5. 顯示
                        cv::imshow("FFmpeg Decoded Frame show on opencv", bgrMat);
                        char key = static_cast<char>(cv::waitKey(1));
                        if (key == 27 || key == 'q' || key == 'Q')
                        {
                            av_packet_unref(packet);
                            keepRunning = false;
                            break;
                        }
                    }
                }
                av_packet_unref(packet); // 確保每個 packet 都被釋放
                if (!keepRunning)
                {
                    break;
                } // 跳出 read_frame 迴圈
            }
        }
    }
    cv::destroyAllWindows();
    // 1. 釋放解碼相關資源
    if (packet)
    {
        av_packet_free(&packet);
    }
    if (pFrame)
    {
        av_frame_free(&pFrame);
    }
    if (sws_ctx)
    {
        sws_freeContext(sws_ctx);
    }
    nppiFree(pDeviceRGB);

    cudaStreamDestroy(cudaStream);
    // 2. 關閉解碼器與輸入串流
    if (pCodecCtx)
    {
        avcodec_free_context(&pCodecCtx);
    }
    if (pFormatCtx)
    {
        avformat_close_input(&pFormatCtx); // 此函式會一併釋放 pFormatCtx
    }
    return 0;
}
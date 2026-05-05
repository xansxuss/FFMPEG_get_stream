#include <iostream>
#include "logger.h"
#include <opencv2/opencv.hpp>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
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

int main()
{
    auto customLogger = customLogger::getInstance();
    customLogger->info("FFMPEG version:{}", av_version_info());

    std::vector<AVHWDeviceType> hw_types = get_supported_hw_types();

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

    AVCodecParameters *pCodecPar = pFormatCtx->streams[videoStream]->codecpar;
    const AVCodec *pCodec = avcodec_find_decoder(pCodecPar->codec_id);
    AVCodecContext *pCodecCtx = avcodec_alloc_context3(pCodec);
    avcodec_parameters_to_context(pCodecCtx, pCodecPar);
    avcodec_open2(pCodecCtx, pCodec, NULL);

    // 3. 初始化 SDL2
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER))
        return -1;

    SDL_Window *window = SDL_CreateWindow("FFmpeg + SDL2 RTSP Player",
                                          SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                          pCodecCtx->width / 2, pCodecCtx->height / 2, SDL_WINDOW_RESIZABLE);

    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, 0);
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_IYUV,
                                             SDL_TEXTUREACCESS_STREAMING, pCodecCtx->width, pCodecCtx->height);

    // 4. 準備轉換與存放 Frame 的空間
    struct SwsContext *sws_ctx = sws_getContext(pCodecCtx->width, pCodecCtx->height,
                                                pCodecCtx->pix_fmt, pCodecCtx->width, pCodecCtx->height,
                                                AV_PIX_FMT_YUV420P, SWS_BILINEAR, NULL, NULL, NULL);

    AVPacket *packet = av_packet_alloc();
    AVFrame *pFrame = av_frame_alloc();

    // 5. 讀取與解碼迴圈
    bool quit = false;
    SDL_Event event;
    while (!quit)
    {
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT)
                quit = true;
        }

        if (av_read_frame(pFormatCtx, packet) >= 0)
        {
            if (packet->stream_index == videoStream)
            {
                if (avcodec_send_packet(pCodecCtx, packet) == 0)
                {
                    while (avcodec_receive_frame(pCodecCtx, pFrame) == 0)
                    {
                        // 更新 SDL 畫面 (假設格式為 YUV420P)
                        SDL_UpdateYUVTexture(texture, NULL,
                                             pFrame->data[0], pFrame->linesize[0],
                                             pFrame->data[1], pFrame->linesize[1],
                                             pFrame->data[2], pFrame->linesize[2]);

                        SDL_RenderClear(renderer);
                        SDL_RenderCopy(renderer, texture, NULL, NULL);
                        SDL_RenderPresent(renderer);
                    }
                }
            }
            av_packet_unref(packet);
        }
    }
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

    // 2. 關閉解碼器與輸入串流
    if (pCodecCtx)
    {
        avcodec_free_context(&pCodecCtx);
    }
    if (pFormatCtx)
    {
        avformat_close_input(&pFormatCtx); // 此函式會一併釋放 pFormatCtx
    }

    // 3. 釋放 SDL2 資源
    if (texture)
    {
        SDL_DestroyTexture(texture);
    }
    if (renderer)
    {
        SDL_DestroyRenderer(renderer);
    }
    if (window)
    {
        SDL_DestroyWindow(window);
    }

    // 4. 清理全體子系統
    SDL_Quit();

    return 0;
}
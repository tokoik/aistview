//
// 地理院地図 3D ビューア
//

// OpenCV の組み込み
#include <opencv2/imgproc/imgproc.hpp>
#include <opencv2/highgui/highgui.hpp>
#if defined(_WIN32)
#  include <windows.h>
#  define _USE_MATH_DEFINES
#  define CV_VERSION_STR CVAUX_STR(CV_MAJOR_VERSION) CVAUX_STR(CV_MINOR_VERSION) CVAUX_STR(CV_SUBMINOR_VERSION)
#  if defined(_DEBUG)
#    define CV_EXT_STR "d.lib"
#  else
#    define CV_EXT_STR ".lib"
#  endif
#  pragma comment(lib, "ws2_32.lib")
#  pragma comment(lib, "vfw32.lib")
#  pragma comment(lib, "avifil32.lib")
#  pragma comment(lib, "ippicvmt.lib")
#  pragma comment(lib, "IlmImf" CV_EXT_STR)
#  pragma comment(lib, "libjasper" CV_EXT_STR)
#  pragma comment(lib, "libjpeg" CV_EXT_STR)
#  pragma comment(lib, "libpng" CV_EXT_STR)
#  pragma comment(lib, "libtiff" CV_EXT_STR)
#  pragma comment(lib, "libwebp" CV_EXT_STR)
#  pragma comment(lib, "zlib" CV_EXT_STR)
#  pragma comment(lib, "opencv_core" CV_VERSION_STR CV_EXT_STR)
#  pragma comment(lib, "opencv_hal" CV_VERSION_STR CV_EXT_STR)
#  pragma comment(lib, "opencv_highgui" CV_VERSION_STR CV_EXT_STR)
#  pragma comment(lib, "opencv_imgproc" CV_VERSION_STR CV_EXT_STR)
#  pragma comment(lib, "opencv_imgcodecs" CV_VERSION_STR CV_EXT_STR)
#  pragma comment(lib, "opencv_videoio" CV_VERSION_STR CV_EXT_STR)
#endif

// 標準ライブラリ
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <memory>

// ウィンドウ関連の処理
#include "Window.h"

// 描画用のシェーダ
#define SHADER "simple"

// シャドウマップ作成用のシェーダ
#define SHADOW "shadow"

// 形状データ
#define MODEL "moon"

//
// メインプログラム
//
int main()
{
  // OpenCV によるビデオキャプチャを初期化する
  cv::VideoCapture camera(0);
  if (!camera.isOpened())
  {
    // カメラが使えなかった
#if defined(_WIN32)
    MessageBox(nullptr, TEXT("カメラが使えません。"), TEXT("すまんのう"), MB_OK);
#else
    std::cerr << "Can't open camera." << std::endl;
#endif
    return EXIT_FAILURE;
  }

#if STEREO == OCULUS
  // Oculus Rift (LibOVR) を初期化する
  ovr_Initialize();

  // プログラム終了時には LibOVR を終了する
  atexit(ovr_Shutdown);
#endif

  // 入力画像のサイズを取得する
  camera.grab();
  const GLsizei capture_width(GLsizei(camera.get(CV_CAP_PROP_FRAME_WIDTH)));
  const GLsizei capture_height(GLsizei(camera.get(CV_CAP_PROP_FRAME_HEIGHT)));

  // GLFW を初期化する
  if (glfwInit() == GL_FALSE)
  {
    // GLFW の初期化に失敗した
#if defined(_WIN32)
    MessageBox(nullptr, TEXT("GLFW の初期化に失敗しました。"), TEXT("すまんのう"), MB_OK);
#else
    std::cerr << "Can't initialize GLFW." << std::endl;
#endif
    return EXIT_FAILURE;
  }

  // プログラム終了時には GLFW を終了する
  atexit(glfwTerminate);

  // OpenGL Version 3.2 Core Profile を選択する
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_STEREO, STEREO == QUADBUFFER);

#if STEREO != NONE && !defined(_DEBUG)
  // 接続されているモニタを捜す
  int mcount;
  GLFWmonitor **const monitors = glfwGetMonitors(&mcount);

  // セカンダリモニタがあればそれを使う
  GLFWmonitor *const monitor(monitors[mcount > 1 ? useSecondary : 0]);

  // モニタのモードを調べる
  const GLFWvidmode* mode(glfwGetVideoMode(monitor));

  // フルスクリーンでウィンドウを開く
  Window window(mode->width, mode->height, "AIST Viewer (STEREO)", monitor);
#else
  // ウィンドウモードでウィンドウを開く
  Window window(1920, 1080, "AIST Viewer");
#endif
  if (!window.get())
  {
    // ウィンドウが作成できなかった
#if defined(_WIN32)
    MessageBox(nullptr, TEXT("GLFW のウィンドウが開けませんでした。"), TEXT("すまんのう"), MB_OK);
#else
    std::cerr << "Can't open GLFW window." << std::endl;
#endif
    return EXIT_FAILURE;
  }

  // 図形を読み込む
  GgObj obj(MODEL ".obj", false);
  if (!obj.get())
  {
    // 図形データが読み込めなかった
#if defined(_WIN32)
    MessageBox(nullptr, TEXT("データファイルの読み込みに失敗しました。"), TEXT("すまんのう"), MB_OK);
#else
    std::cerr << "Can't read data file: " MODEL ".obj" << std::endl;
#endif
    return EXIT_FAILURE;
  }

  // 描画用のシェーダプログラムを読み込む
  GgSimpleShader shader(SHADER ".vert", SHADER ".frag");
  if (!shader.get())
  {
    // シェーダが読み込めなかった
#if defined(_WIN32)
    MessageBox(nullptr, TEXT("シェーダファイルの読み込みに失敗しました。"), TEXT("すまんのう"), MB_OK);
#else
    std::cerr << "Can't read shader file: " SHADER ".vert and/or " SHADER ".frag" << demfile << std::endl;
#endif
    return EXIT_FAILURE;
  }

  // 投影する映像のテクスチャのサンプラの場所を取り出す
  const GLuint imageLoc(glGetUniformLocation(shader.get(), "image"));

  // シャドウマップのテクスチャのサンプラの場所を取り出す
  const GLuint depthLoc(glGetUniformLocation(shader.get(), "depth"));

  // テクスチャ変換行列の場所を取り出す
  const GLuint mtLoc(glGetUniformLocation(shader.get(), "mt"));

  // シャドウマップ作成用のシェーダを読み込む
  GgSimpleShader shadow(SHADOW ".vert", SHADOW ".frag");
  if (!shadow.get())
  {
    // シェーダが読み込めなかった
#if defined(_WIN32)
    MessageBox(nullptr, TEXT("シェーダファイルの読み込みに失敗しました。"), TEXT("すまんのう"), MB_OK);
#else
    std::cerr << "Can't read shader file: " SHADOW ".vert and/or " SHADOW ".frag" << demfile << std::endl;
#endif
    return EXIT_FAILURE;
  }

  // シャドウマップ作成用の変換行列の場所を取り出す
  const GLuint msLoc(glGetUniformLocation(shadow.get(), "ms"));

  // 投影する画像を保存するテクスチャを準備する
  GLuint image;
  glGenTextures(1, &image);
  glBindTexture(GL_TEXTURE_RECTANGLE, image);
  glTexImage2D(GL_TEXTURE_RECTANGLE, 0, GL_RGB, capture_width, capture_height, 0, GL_BGR, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

  // テクスチャの境界色を指定する (投影像の外側の漏洩光の強度として使う)
  const GLfloat borderColor[] = { 0.4f, 0.4f, 0.4f, 1.0f };
  glTexParameterfv(GL_TEXTURE_RECTANGLE, GL_TEXTURE_BORDER_COLOR, borderColor);

  // FBO のサイズはキャプチャ画像と同じにする
  const GLsizei fbo_width(capture_width), fbo_height(capture_height);

  // シャドウマップを作成する FBO 用のテクスチャを準備する
  GLuint depth;
  glGenTextures(1, &depth);
  glBindTexture(GL_TEXTURE_RECTANGLE, depth);
  glTexImage2D(GL_TEXTURE_RECTANGLE, 0, GL_DEPTH_COMPONENT, fbo_width, fbo_height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

  // テクスチャの境界深度を指定する (最初の要素がデプステクスチャの外側の深度として使われる)
  const GLfloat borderDepth[] = { 1.0f, 1.0f, 1.0f, 1.0f };
  glTexParameterfv(GL_TEXTURE_RECTANGLE, GL_TEXTURE_BORDER_COLOR, borderDepth);

  // 書き込むポリゴンのテクスチャ座標値の r 要素とテクスチャとの比較を行うようにする
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);

  // もし r 要素の値がテクスチャの値以下なら真 (つまり日向)
  glTexParameteri(GL_TEXTURE_RECTANGLE, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

  // シャドウマップを取得する FBO 用を準備する
  GLuint fb;
  glGenFramebuffers(1, &fb);
  glBindFramebuffer(GL_FRAMEBUFFER, fb);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_RECTANGLE, depth, 0);

  // 視野変換行列 (視点の位置の初期値を光源の位置にする)
  const GgMatrix mv(ggLookat(light.position[0], light.position[1], light.position[2], 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f));
  const GLfloat distance(sqrt(ggDot3(light.position, light.position)));

  // 投影像のアスペクト比
  const GLfloat aspect(GLfloat(capture_width) / GLfloat(capture_height));

  // 隠面消去処理を有効にする
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_CULL_FACE);

  // 背景色を設定する
  glClearColor(back[0], back[1], back[2], back[3]);

  // ウィンドウが開いている間くり返し描画する
  while (!window.shouldClose())
  {
    if (camera.grab())
    {
      // キャプチャ映像から画像を切り出す
      cv::Mat frame;
      camera.retrieve(frame, 3);

      // 切り出した画像をテクスチャに転送する
      glBindTexture(GL_TEXTURE_RECTANGLE, image);
      glTexSubImage2D(GL_TEXTURE_RECTANGLE, 0, 0, 0, frame.cols, frame.rows, GL_BGR, GL_UNSIGNED_BYTE, frame.data);
    }

    // シャドウマッピング用の変換行列
    const GgMatrix ms(ggPerspective(window.getZoom(), aspect, distance - 1.8f, distance + 1.8f).rotateX(0.2f) * window.getMv());

    // 描画先をフレームバッファオブジェクトに切り替える
    glBindFramebuffer(GL_FRAMEBUFFER, fb);

    // カラーバッファは無いので読み書きしない
    glDrawBuffer(GL_NONE);

    // デプスバッファだけを消去する
    glClear(GL_DEPTH_BUFFER_BIT);

    // ビューポートを FBO のサイズに設定する
    glViewport(0, 0, fbo_width, fbo_height);

    // シャドウマップに使うデプステクスチャ作成用のシェーダを選択する
    shadow.use();

    // シャドウマッピング用の投影変換行列を設定する
    glUniformMatrix4fv(msLoc, 1, GL_FALSE, ms.get());

    // デプステクスチャの作成には図形の材質設定は必要ない
    obj.attachShader(nullptr);

    // 背面ポリゴンだけをシャドウマップ用のフレームバッファオブジェクトに描画する
    glCullFace(GL_FRONT);
    obj.draw();
    glCullFace(GL_BACK);

    // 描画先を通常のフレームバッファに切り替える
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // カラーバッファへの書き込みを有効にする (ダブルバッファリングなのでバックバッファに描く)
    glDrawBuffer(GL_BACK);

    // 画面クリア
    window.clear();

    // 描画用のシェーダプログラムの使用開始
    shader.use();
    shader.setLight(light);
    shader.setMaterial(material);

    // 図形の材質設定を行う
    obj.attachShader(shader);

    // シャドウマップの作成に使った投影変換行列を投影像のテクスチャ変換行列に使う
    glUniformMatrix4fv(mtLoc, 1, GL_FALSE, ms.get());

    // 投影する映像のテクスチャユニットを指定する
    glUniform1i(imageLoc, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_RECTANGLE, image);

    // シャドウマップのテクスチャユニットを指定する
    glUniform1i(depthLoc, 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_RECTANGLE, depth);

#if STEREO == NONE
    // 単眼のモデルビュープロジェクション変換行列を設定する
    shader.loadMatrix(window.getMp(), window.getMw());

    // 図形を描画する
    obj.draw();
#else
    // 左目のモデルビュープロジェクション変換行列を設定する
    shader.loadMatrix(window.getMpL(), window.getMwL());

    // 図形を描画する
    obj.draw();

    // 右目のモデルビュープロジェクション変換行列を設定する
    shader.loadMatrix(window.getMpR(), window.getMwR());

    // 図形を描画する
    obj.draw();
#endif

    // バッファを入れ替える
    window.swapBuffers();
  }
}

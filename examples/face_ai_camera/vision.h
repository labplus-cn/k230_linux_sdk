#pragma once
#include "face_detection.h"
#include <array>
#include <numeric>
#include <cmath>

using Feature = std::array<float,192>;

inline Feature normalize(Feature a) {
    double n=std::sqrt(std::inner_product(a.begin(),a.end(),a.begin(),0.0));
    if(!std::isfinite(n) || n<1e-6) throw std::runtime_error("invalid feature");
    for(auto &x:a) x/=n;
    return a;
}
inline float similarity(const Feature &a,const Feature &b) {
    return std::clamp(50.f+50.f*std::inner_product(a.begin(),a.end(),b.begin(),0.f),0.f,100.f);
}

class Encoder : public AIBase {
public:
    Encoder(): AIBase("mbface.kmodel","mbface",0) {
        if(input_shapes_.at(0)!=std::vector<int>{1,3,128,128} ||
           output_shapes_.at(0)!=std::vector<int>{1,1,1,192})
            throw std::runtime_error("wrong mbface model");
    }

    Feature extract(const cv::Mat &bgr,const FaceDetectionInfo &face) {
        // Least-squares similarity transform from five points to a 128px crop.
        static const float dst[]={38.2946,51.6963,73.5318,51.5014,56.0252,71.7366,
                                  41.5493,92.3655,70.7299,92.2041};
        cv::Mat_<double> A(10,4), B(10,1), k;
        auto &p=face.sparse_kps.points;
        for(int i=0;i<10;i+=2) {
            double x=p[i],y=p[i+1];
            A.row(i) << x,-y,1.,0.;
            A.row(i+1) << y,x,0.,1.;
            B.at<double>(i)=dst[i]*128./112.;
            B.at<double>(i+1)=dst[i+1]*128./112.;
        }
        cv::solve(A,B,k,cv::DECOMP_SVD);
        auto q=k.ptr<double>();
        cv::Matx23d transform(q[0],-q[1],q[2],q[1],q[0],q[3]);
        cv::Mat crop;
        cv::warpAffine(bgr,crop,transform,{128,128});
        runtime_tensor tensor=get_input_tensor(0);
        {
            auto map=tensor.impl()->to_host().unwrap()->buffer().as_host().unwrap()
                .map(map_access_::map_write).unwrap();
            auto data=reinterpret_cast<uint8_t*>(map.buffer().data());
            cv::Mat planes[3];
            for(int i=0;i<3;i++) planes[i]=cv::Mat(128,128,CV_8U,data+(2-i)*128*128);
            cv::split(crop,planes);
        }
        hrt::sync(tensor,sync_op_t::sync_write_back,true).expect("flush face crop");
        run();
        get_output();
        Feature feature;
        std::copy_n(p_outputs_[0],feature.size(),feature.begin());
        return normalize(feature);
    }
};

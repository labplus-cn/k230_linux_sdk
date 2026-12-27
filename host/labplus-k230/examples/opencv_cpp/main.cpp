#include <opencv2/core.hpp>
#include <iostream>

int main() {
    cv::Mat image(4, 5, CV_8UC1, cv::Scalar(4));
    const double result = cv::sum(image)[0];
    std::cout << result << std::endl;
    return result == 80 ? 0 : 1;
}

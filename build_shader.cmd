@ECHO OFF

SET DEFAULT_SHADER=res/main.shader
SET BUILD_ROOT_SIGNATURE=%1

dxc.exe %DEFAULT_SHADER% -Qstrip_debug -O3 -T vs_5_0 -Ges -E VSMain -nologo -Fo res/vertex.bin
dxc.exe %DEFAULT_SHADER% -Qstrip_debug -O3 -T ps_5_0 -Ges -E PSMain -nologo -Fo res/pixel.bin
IF /I "%BUILD_ROOT_SIGNATURE%"=="TRUE" (
	dxc.exe %DEFAULT_SHADER% /T rootsig_1_1 /E MainRootSignature -rootsig-define MainRootSignature -Fo res/root_sig.bin
)

@ECHO ON
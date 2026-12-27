int controllerTests();int transportTests();int hardwareTests();int diagnosticsTests();
int main(){return controllerTests()||transportTests()||hardwareTests()||diagnosticsTests();}

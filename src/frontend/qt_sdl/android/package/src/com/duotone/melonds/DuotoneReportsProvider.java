// Duotone crash reports: the share sheet's FileProvider (DuotoneReports.share). Its own class only
// because a manifest can't name androidx's FileProvider twice, and Qt's (…qtprovider) already does.
package com.duotone.melonds;

import androidx.core.content.FileProvider;

public class DuotoneReportsProvider extends FileProvider
{
}
